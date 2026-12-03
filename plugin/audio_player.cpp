#include "audio_player.hpp"

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <xaudio2.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>

namespace narr {

namespace {

template <class T>
struct Com {
  T* p = nullptr;
  ~Com() { reset(); }
  void reset() {
    if (p) p->Release();
    p = nullptr;
  }
  T** put() {
    reset();
    return &p;
  }
  T* operator->() const { return p; }
  explicit operator bool() const { return p != nullptr; }
};

struct Pcm {
  WAVEFORMATEX fmt{};
  std::vector<BYTE> data;
};

// Decodifica o arquivo inteiro para PCM 16 bits (as falas têm poucos segundos).
bool decode(const std::filesystem::path& file, Pcm& out) {
  Com<IMFSourceReader> reader;
  if (FAILED(MFCreateSourceReaderFromURL(file.c_str(), nullptr, reader.put()))) return false;
  const DWORD stream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
  reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
  reader->SetStreamSelection(stream, TRUE);

  Com<IMFMediaType> want;
  if (FAILED(MFCreateMediaType(want.put()))) return false;
  want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
  want->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
  want->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
  if (FAILED(reader->SetCurrentMediaType(stream, nullptr, want.p))) return false;

  Com<IMFMediaType> got;
  if (FAILED(reader->GetCurrentMediaType(stream, got.put()))) return false;
  WAVEFORMATEX* wfx = nullptr;
  UINT32 size = 0;
  if (FAILED(MFCreateWaveFormatExFromMFMediaType(got.p, &wfx, &size))) return false;
  std::memcpy(&out.fmt, wfx, sizeof(WAVEFORMATEX));
  out.fmt.wFormatTag = WAVE_FORMAT_PCM;
  out.fmt.cbSize = 0;
  CoTaskMemFree(wfx);

  out.data.clear();
  while (true) {
    DWORD flags = 0;
    Com<IMFSample> sample;
    if (FAILED(reader->ReadSample(stream, 0, nullptr, &flags, nullptr, sample.put()))) return false;
    if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
    if (!sample) continue;
    Com<IMFMediaBuffer> buf;
    if (FAILED(sample->ConvertToContiguousBuffer(buf.put()))) return false;
    BYTE* bytes = nullptr;
    DWORD len = 0;
    if (SUCCEEDED(buf->Lock(&bytes, nullptr, &len))) {
      out.data.insert(out.data.end(), bytes, bytes + len);
      buf->Unlock();
    }
  }
  return !out.data.empty();
}

bool sameFormat(const WAVEFORMATEX& a, const WAVEFORMATEX& b) {
  return a.nChannels == b.nChannels && a.nSamplesPerSec == b.nSamplesPerSec && a.wBitsPerSample == b.wBitsPerSample;
}

}  // namespace

AudioPlayer::AudioPlayer() {
  thread_ = std::thread([this] { run(); });
  std::unique_lock lock(m_);
  cv_.wait_for(lock, std::chrono::seconds(5), [this] { return ready_; });
}

AudioPlayer::~AudioPlayer() {
  {
    std::lock_guard lock(m_);
    quit_ = true;
  }
  cv_.notify_all();
  if (thread_.joinable()) thread_.join();
}

void AudioPlayer::play(uint64_t id, const std::filesystem::path& file, int volume) {
  {
    std::lock_guard lock(m_);
    cmds_.push_back({Cmd::Play, id, file, volume});
  }
  cv_.notify_all();
}

void AudioPlayer::stop() {
  {
    std::lock_guard lock(m_);
    cmds_.push_back({Cmd::Stop});
  }
  cv_.notify_all();
}

AudioPlayer::Progress AudioPlayer::progress() const {
  std::lock_guard lock(m_);
  return progress_;
}

std::string AudioPlayer::error() const {
  std::lock_guard lock(m_);
  return error_;
}

void AudioPlayer::run() {
  const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  const bool mf = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
  Com<IXAudio2> xa;
  IXAudio2MasteringVoice* master = nullptr;
  IXAudio2SourceVoice* source = nullptr;
  WAVEFORMATEX sourceFmt{};
  bool okInit = mf && SUCCEEDED(XAudio2Create(xa.put(), 0, XAUDIO2_DEFAULT_PROCESSOR)) &&
                SUCCEEDED(xa->CreateMasteringVoice(&master));
  {
    std::lock_guard lock(m_);
    if (!okInit) error_ = "Não foi possível iniciar o áudio (XAudio2/Media Foundation).";
    ready_ = true;
  }
  ok_ = okInit;
  cv_.notify_all();

  Pcm pcm;  // precisa viver enquanto o XAudio2 toca o buffer
  uint64_t currentId = 0;
  UINT64 baseSamples = 0;  // SamplesPlayed é cumulativo na voz: guarda o valor no início da fala
  double totalSec = 0;
  auto setProgress = [this](uint64_t id, double played, double total) {
    std::lock_guard lock(m_);
    progress_ = {id, played, total};
  };
  while (true) {
    Cmd cmd{Cmd::Stop};
    bool have = false;
    {
      std::unique_lock lock(m_);
      cv_.wait_for(lock, std::chrono::milliseconds(30), [this] { return quit_ || !cmds_.empty(); });
      if (quit_) break;
      if (!cmds_.empty()) {
        cmd = std::move(cmds_.front());
        cmds_.pop_front();
        have = true;
      }
    }
    if (!okInit) continue;
    if (have) {
      if (source) {
        source->Stop();
        source->FlushSourceBuffers();
      }
      currentId = 0;
      if (cmd.kind == Cmd::Play) {
        Pcm next;
        if (!decode(cmd.file, next)) {
          std::lock_guard lock(m_);
          error_ = "Falha ao decodificar " + cmd.file.filename().string();
          lastCompleted_ = std::max(lastCompleted_.load(), cmd.id);  // não trava a narração
          continue;
        }
        if (source && !sameFormat(sourceFmt, next.fmt)) {
          source->DestroyVoice();
          source = nullptr;
        }
        if (!source) {
          if (FAILED(xa->CreateSourceVoice(&source, &next.fmt))) {
            source = nullptr;
            lastCompleted_ = std::max(lastCompleted_.load(), cmd.id);
            continue;
          }
          sourceFmt = next.fmt;
        }
        // espera o flush terminar antes de trocar o buffer que o XAudio2 lê
        XAUDIO2_VOICE_STATE st{};
        for (int i = 0; i < 50; ++i) {
          source->GetState(&st, XAUDIO2_VOICE_NOSAMPLESPLAYED);
          if (st.BuffersQueued == 0) break;
          Sleep(2);
        }
        pcm = std::move(next);
        XAUDIO2_BUFFER buf{};
        buf.AudioBytes = static_cast<UINT32>(pcm.data.size());
        buf.pAudioData = pcm.data.data();
        buf.Flags = XAUDIO2_END_OF_STREAM;
        source->SetVolume(cmd.volume / 100.0f);
        XAUDIO2_VOICE_STATE before{};
        source->GetState(&before, 0);
        baseSamples = before.SamplesPlayed;
        totalSec = static_cast<double>(pcm.data.size()) / pcm.fmt.nBlockAlign / pcm.fmt.nSamplesPerSec;
        if (SUCCEEDED(source->SubmitSourceBuffer(&buf)) && SUCCEEDED(source->Start())) currentId = cmd.id;
        else lastCompleted_ = std::max(lastCompleted_.load(), cmd.id);
      }
      if (currentId == 0) setProgress(0, 0, 0);
    }
    if (currentId != 0 && source) {
      XAUDIO2_VOICE_STATE st{};
      source->GetState(&st, 0);
      if (st.BuffersQueued == 0) {
        lastCompleted_ = currentId;
        currentId = 0;
        setProgress(0, 0, 0);
      } else {
        setProgress(currentId, static_cast<double>(st.SamplesPlayed - baseSamples) / sourceFmt.nSamplesPerSec, totalSec);
      }
    }
  }
  if (source) source->DestroyVoice();
  if (master) master->DestroyVoice();
  xa.reset();
  if (mf) MFShutdown();
  if (SUCCEEDED(co)) CoUninitialize();
}

}  // namespace narr
