#include "infrastructure/audio_engine.h"

#include "domain/blinker_alarm.h"
#include "infrastructure/log.h"
#include "infrastructure/wav_file.h"
#include "shared/ipc.h"

#include <windows.h>
#include <mmreg.h>
#include <objbase.h>
#include <xaudio2.h>

#include <algorithm>

namespace aa {

namespace {

WAVEFORMATEX waveFormat(const Wav &wav) {
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = wav.channels;
    format.nSamplesPerSec = wav.sampleRate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = static_cast<WORD>(wav.channels * sizeof(int16_t));
    format.nAvgBytesPerSec = wav.sampleRate * format.nBlockAlign;
    return format;
}

void stopVoice(IXAudio2SourceVoice *voice) {
    if (!voice) return;
    voice->Stop();
    voice->FlushSourceBuffers();
}

const char *levelName(BrakeLevel level) {
    return level == BrakeLevel::High ? "som do freio, temperatura alta" : "som do freio, temperatura baixa";
}

// Caminho do som: na pasta nova; se o arquivo nao estiver la, na pasta do nome antigo (quem tinha um
// WAV proprio em airbrake_audio\ continua ouvindo ele depois da troca de nome).
std::wstring soundPath(const std::wstring &dir, const std::wstring &legacyDir, const std::wstring &name) {
    const std::wstring primary = dir + name;
    if (legacyDir.empty() || GetFileAttributesW(primary.c_str()) != INVALID_FILE_ATTRIBUTES) return primary;
    const std::wstring old = legacyDir + name;
    return GetFileAttributesW(old.c_str()) != INVALID_FILE_ATTRIBUTES ? old : primary;
}

constexpr int kAirSlot = kBrakeLevels; // indice da saida de ar em path_/next_

} // namespace

// ------------------------------------------------------------------ thread de carga

void AudioEngine::start(const Config &config, const std::wstring &soundDir, const std::wstring &legacyDir,
                        LoadedCallback onLoaded) {
    if (worker_.joinable()) return;
    loading_.store(true, std::memory_order_release);
    worker_ = std::thread([this, config, soundDir, legacyDir, onLoaded = std::move(onLoaded)] {
        run(config, soundDir, legacyDir, onLoaded);
    });
}

void AudioEngine::run(const Config &config, const std::wstring &soundDir, const std::wstring &legacyDir,
                      const LoadedCallback &onLoaded) {
    // O dispositivo e aberto aqui (nao na thread do jogo): o COM precisa estar iniciado nesta thread.
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const ULONGLONG begin = GetTickCount64();

    std::string error;
    const bool ok = load(config, soundDir, legacyDir, error);
    if (ok) ready_.store(true, std::memory_order_release);
    loading_.store(false, std::memory_order_release);
    if (onLoaded) onLoaded(ok, error, static_cast<unsigned>(GetTickCount64() - begin));
    if (ok) serveBoostRequests();
    releaseDevice(); // na mesma thread que abriu, antes de encerrar o COM
    if (SUCCEEDED(com)) CoUninitialize();
}

bool AudioEngine::load(const Config &config, const std::wstring &soundDir, const std::wstring &legacyDir,
                       std::string &error) {
    path_[static_cast<int>(BrakeLevel::Low)] = soundPath(soundDir, legacyDir, config.brakeLowFile);
    path_[static_cast<int>(BrakeLevel::High)] = soundPath(soundDir, legacyDir, config.brakeFile);
    path_[kAirSlot] = soundPath(soundDir, legacyDir, config.airFile);

    if (!loadBrakeLoop(BrakeLevel::Low, path_[static_cast<int>(BrakeLevel::Low)], config.loopStartLowS, config.boostDb,
                       error)) {
        error = std::string(levelName(BrakeLevel::Low)) + " (" + ipc::narrow(config.brakeLowFile) + "): " + error;
        return false;
    }
    if (!loadBrakeLoop(BrakeLevel::High, path_[static_cast<int>(BrakeLevel::High)], config.loopStartS, config.boostDb,
                       error)) {
        error = std::string(levelName(BrakeLevel::High)) + " (" + ipc::narrow(config.brakeFile) + "): " + error;
        return false;
    }
    if (!loadWavFile(path_[kAirSlot], air_, error)) {
        error = "som da saida de ar (" + ipc::narrow(config.airFile) + "): " + error;
        return false;
    }
    applyBoost(air_.samples, config.boostDb);
    loadBlinker(config, soundPath(soundDir, legacyDir, config.blinkerFile));
    return openDevice(error);
}

bool AudioEngine::loadBrakeLoop(BrakeLevel level, const std::wstring &path, float loopStartS, float boostDb,
                                std::string &error) {
    BrakeLoop &b = loop(level);
    if (!loadWavFile(path, b.wav, error)) return false;
    applyBoost(b.wav.samples, boostDb);
    b.loopStartFrame =
        std::min(b.wav.frames - 1, static_cast<uint32_t>(loopStartS * static_cast<float>(b.wav.sampleRate)));
    return true;
}

// Apito embutido, ou o WAV de [blinker] file. Um arquivo ruim nao derruba o plugin: cai no apito.
void AudioEngine::loadBlinker(const Config &config, const std::wstring &path) {
    blinker_ = makeBlinkerBeep();
    if (config.blinkerFile.empty()) return;
    Wav custom;
    std::string error;
    if (loadWavFile(path, custom, error)) {
        blinker_ = std::move(custom);
    } else {
        log::warn("Som da seta (%s): %s. Usando o apito embutido.", ipc::narrow(config.blinkerFile).c_str(),
                  error.c_str());
    }
}

bool AudioEngine::openDevice(std::string &error) {
    if (FAILED(XAudio2Create(&xaudio_, 0, XAUDIO2_DEFAULT_PROCESSOR))) {
        error = "XAudio2Create falhou";
        return false;
    }
    if (FAILED(xaudio_->CreateMasteringVoice(&master_))) {
        error = "nenhum dispositivo de saida de audio";
        return false;
    }
    for (BrakeLoop &b : brake_) {
        const WAVEFORMATEX loopFormat = waveFormat(b.wav);
        if (FAILED(xaudio_->CreateSourceVoice(&b.voice, &loopFormat))) {
            error = "CreateSourceVoice falhou";
            return false;
        }
    }
    const WAVEFORMATEX airFormat = waveFormat(air_);
    const WAVEFORMATEX blinkerFormat = waveFormat(blinker_);
    if (FAILED(xaudio_->CreateSourceVoice(&airVoice_, &airFormat)) ||
        FAILED(xaudio_->CreateSourceVoice(&blinkerVoice_, &blinkerFormat))) {
        error = "CreateSourceVoice falhou";
        return false;
    }
    return true;
}

void AudioEngine::releaseDevice() {
    for (BrakeLoop &b : brake_) {
        if (b.voice) b.voice->DestroyVoice();
        b.voice = nullptr;
    }
    if (airVoice_) airVoice_->DestroyVoice();
    if (blinkerVoice_) blinkerVoice_->DestroyVoice();
    if (master_) master_->DestroyVoice();
    if (xaudio_) xaudio_->Release();
    airVoice_ = nullptr;
    blinkerVoice_ = nullptr;
    master_ = nullptr;
    xaudio_ = nullptr;
}

void AudioEngine::shutdown() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    if (worker_.joinable()) worker_.join(); // espera uma carga em andamento terminar
    ready_.store(false, std::memory_order_release);
    releaseDevice();
}

// ------------------------------------------------------------------ ganho

void AudioEngine::requestBoost(float gainDb) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        requestedDb_ = gainDb; // varios pedidos seguidos (arrastando o controle) viram um so: vale o ultimo
        hasRequest_ = true;
    }
    wake_.notify_one();
}

void AudioEngine::serveBoostRequests() {
    const auto hasWork = [this] { return stopping_ || hasRequest_ || hasNewRetired_; };
    std::unique_lock<std::mutex> lock(mutex_);
    while (!stopping_) {
        if (retired_.empty()) {
            wake_.wait(lock, hasWork);
        } else if (!wake_.wait_for(lock, kRetireDelay, hasWork)) {
            // Passou o prazo sem troca nova: o XAudio2 ja largou os buffers antigos. Libera fora do lock.
            std::vector<std::vector<int16_t>> unused;
            unused.swap(retired_);
            lock.unlock();
            unused.clear();
            lock.lock();
            continue;
        }
        if (stopping_) return;
        hasNewRetired_ = false; // troca nova: o prazo recomeca na proxima volta
        if (!hasRequest_) continue;
        const float gainDb = requestedDb_;
        hasRequest_ = false;
        lock.unlock();
        recomputeBoost(gainDb);
        lock.lock();
    }
}

// Le os WAV de novo e aplica o ganho fora do lock; so a troca dos vetores (O(1)) acontece dentro dele.
void AudioEngine::recomputeBoost(float gainDb) {
    std::vector<int16_t> fresh[kSounds];
    for (int i = 0; i < kSounds; ++i) {
        const Wav &current = i == kAirSlot ? air_ : brake_[i].wav;
        Wav wav;
        std::string error;
        // O arquivo mudou no disco desde a partida: nao arrisca trocar o buffer por outro de tamanho diferente.
        if (!loadWavFile(path_[i], wav, error) || wav.frames != current.frames ||
            wav.channels != current.channels) {
            log::warn("Nao consegui aplicar o ganho novo (%ls): %s. Os sons ficam como estavam.", path_[i].c_str(),
                      error.empty() ? "o arquivo mudou" : error.c_str());
            return;
        }
        applyBoost(wav.samples, gainDb);
        fresh[i] = std::move(wav.samples);
    }
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < kSounds; ++i) next_[i].swap(fresh[i]); // o que sobrar em fresh (pedido antigo) e liberado ao sair
    boostReady_.store(true, std::memory_order_release);
}

void AudioEngine::commitBoost() {
    if (!ready() || !boostReady()) return;
    {
        std::lock_guard<std::mutex> lock(mutex_); // so fica preso durante as trocas da thread de carga: microssegundos
        for (int i = 0; i < kSounds; ++i) {
            std::vector<int16_t> &target = i == kAirSlot ? air_.samples : brake_[i].wav.samples;
            if (next_[i].empty()) continue;
            target.swap(next_[i]);
            // O antigo nao e liberado aqui: Stop/Flush sao assincronos e o XAudio2 ainda pode estar lendo.
            retired_.push_back(std::move(next_[i]));
            next_[i].clear();
        }
        hasNewRetired_ = true;
        boostReady_.store(false, std::memory_order_release);
    }
    wake_.notify_one();
}

// ------------------------------------------------------------------ voz

void AudioEngine::brakeStart(BrakeLevel level) {
    if (!ready()) return;
    BrakeLoop &b = loop(level);
    if (!b.voice) return;
    stopVoice(b.voice);
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = static_cast<UINT32>(b.wav.samples.size() * sizeof(int16_t));
    buffer.pAudioData = reinterpret_cast<const BYTE *>(b.wav.samples.data());
    buffer.LoopBegin = b.loopStartFrame;
    buffer.LoopLength = 0; // ate o fim do arquivo
    buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
    b.voice->SubmitSourceBuffer(&buffer);
    b.voice->SetVolume(0.0f);
    b.voice->Start();
}

void AudioEngine::brakeSetVolume(BrakeLevel level, float volume) {
    if (!ready()) return;
    if (IXAudio2SourceVoice *v = loop(level).voice) v->SetVolume(volume);
}

void AudioEngine::brakeStop(BrakeLevel level) {
    if (ready()) stopVoice(loop(level).voice);
}

void AudioEngine::airPlay(float volume) {
    if (!ready() || !airVoice_) return;
    stopVoice(airVoice_);
    XAUDIO2_BUFFER buffer{};
    buffer.Flags = XAUDIO2_END_OF_STREAM;
    buffer.AudioBytes = static_cast<UINT32>(air_.samples.size() * sizeof(int16_t));
    buffer.pAudioData = reinterpret_cast<const BYTE *>(air_.samples.data());
    airVoice_->SubmitSourceBuffer(&buffer);
    airVoice_->SetVolume(volume);
    airVoice_->Start();
}

void AudioEngine::airSetVolume(float volume) {
    if (ready() && airVoice_) airVoice_->SetVolume(volume);
}

void AudioEngine::airStop() {
    if (ready()) stopVoice(airVoice_);
}

void AudioEngine::blinkerPlay(float volume) {
    if (!ready() || !blinkerVoice_) return;
    stopVoice(blinkerVoice_);
    XAUDIO2_BUFFER buffer{};
    buffer.Flags = XAUDIO2_END_OF_STREAM;
    buffer.AudioBytes = static_cast<UINT32>(blinker_.samples.size() * sizeof(int16_t));
    buffer.pAudioData = reinterpret_cast<const BYTE *>(blinker_.samples.data());
    blinkerVoice_->SubmitSourceBuffer(&buffer);
    blinkerVoice_->SetVolume(volume);
    blinkerVoice_->Start();
}

void AudioEngine::blinkerStop() {
    if (ready()) stopVoice(blinkerVoice_);
}

} // namespace aa
