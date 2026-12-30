// XTronical I2S Audio Library, angepasst: Ringpuffer für I2S (ESP32)
// Basis: XT_I2S_Audio - Kopie
// Änderungen: Ringbuffer + Consumer Task + Stabilitäts- und Performance-Fixes
// (c) XTronical 2018-2021, Anpassungen 2025

#include "XT_I2S_Audio.h"
#include <math.h>
#include <cstring>
#include <algorithm>
#include <HardwareSerial.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "sound_store.h"

WavHeader_Struct WavHeader; // Used as a place to store the header data from the wav data

// Einheitlicher Schalter fuer die sonst unbedingten, haeufigen
// Debug-Ausgaben (Play()/Init()/WAV-Header-Dump). Standardmaessig aus;
// ueber ein #define hier oder spaeter einen Web-/CRSF-Schalter aktivierbar.
bool g_audioDebug = false;

static portMUX_TYPE s_ringInitMux = portMUX_INITIALIZER_UNLOCKED;

/**********************************************************************************************************************/
/* SD-Zugriff + Hintergrund-Nachlade-Task (Punkt 2)                                                                    */
/**********************************************************************************************************************/
// Serialisiert allen SD-Zugriff (SD.open()/read()/close()/seek()) ueber alle
// XT_Wav_Class-Objekte hinweg: sowohl der Hintergrund-Task als auch die
// synchronen Notfall-Rueckfaelle (ReadFile()) und LoadWavFile()/UnLoadWavFile()
// im Hauptloop nehmen denselben Mutex, bevor sie die SD-Karte anfassen.
static SemaphoreHandle_t sdMutex = nullptr;
QueueHandle_t g_sdRefillQueue = nullptr;
static TaskHandle_t sdReaderTaskHandle = nullptr;
static volatile uint32_t s_sdUnderrunCount = 0;

// Siehe Erklaerung in XT_I2S_Audio.h - erlaubt WebServerManager.cpp,
// denselben Mutex wie der Audio-Player zu nehmen, bevor es fuer das
// Konfigurations-Backup selbst auf die SD-Karte zugreift.
bool sdMutexTake(uint32_t timeoutMs) {
    if (!sdMutex) return true; // noch nicht angelegt -> noch kein Sound geladen, kein Konflikt moeglich
    return xSemaphoreTake(sdMutex, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}
void sdMutexGive() {
    if (sdMutex) xSemaphoreGive(sdMutex);
}

static void sdReaderTaskFn(void *)
{
    XT_Wav_Class *obj;
    for (;;)
    {
        if (xQueueReceive(g_sdRefillQueue, &obj, portMAX_DELAY) == pdTRUE && obj != nullptr)
        {
            xSemaphoreTake(sdMutex, portMAX_DELAY);
            obj->ReadIntoBack();
            xSemaphoreGive(sdMutex);
        }
    }
}

/**********************************************************************************************************************/
/* Playlist-Mutex (Punkt 1)                                                                                            */
/**********************************************************************************************************************/
// Schuetzt FirstPlayListItem/LastPlayListItem sowie die Previous/NextItem-
// Verkettung. Play()/Stop()/StopAllSounds() werden aus dem Arduino-loop()
// aufgerufen, MixSamples() dagegen aus dem I2SProducer-Task (siehe unten) -
// ohne dieses Schloss konnten beide Seiten gleichzeitig an denselben
// Zeigern schreiben (beschaedigte Liste, verlorene/haengende Sounds).
// Rekursiv, weil Play()/Stop() intern AlreadyPlaying()/RemoveFromPlayList()/
// StopAllSounds() aufrufen, die denselben Schutz brauchen - mit einem
// normalen Mutex wuerde das im selben Task sofort blockieren (Deadlock).
static SemaphoreHandle_t playlistMutex = nullptr;
struct PlaylistLockGuard {
    PlaylistLockGuard()  { xSemaphoreTakeRecursive(playlistMutex, portMAX_DELAY); }
    ~PlaylistLockGuard() { xSemaphoreGiveRecursive(playlistMutex); }
};


/**********************************************************************************************************************/
/* Ringbuffer configuration                                                                                           */
/**********************************************************************************************************************/
// SLOT_BYTES muss Vielfaches von 4 sein. Passend zum DMA-Puffer (dma_frame_num) waehlen.
#define SLOT_BYTES       512
#define SLOT_WORDS       (SLOT_BYTES / 4)
#define RING_SLOTS       16 // erhöht auf 16 für besseren Puffer
static_assert((RING_SLOTS & (RING_SLOTS - 1)) == 0, "RING_SLOTS must be power of two");

// v0.20: Stack der drei Sound-Tasks (I2SConsumer, I2SProducer, SDReader)
// von 4 KB auf 8 KB (wie Multiswitch-Sound v1.21). Der Mischer (FillBuffer ->
// MixSamples -> Playlist-Schloss/Ringpuffer) hatte dort im Absturzlog einen
// Stack-Ueberlauf (TG1WDT-Neustartschleife, WLAN-Abbrueche). Kostet 12 KB Heap.
#define SOUND_TASK_STACK 8192

static uint32_t ringBuffer[RING_SLOTS][SLOT_WORDS];
// use larger index type to avoid surprises if RING_SLOTS grows
static volatile uint32_t ringHead = 0;
static volatile uint32_t ringTail = 0;
static SemaphoreHandle_t ringMutex = nullptr;
static SemaphoreHandle_t slotCountSem = nullptr;  // gefüllte Slots
static SemaphoreHandle_t freeSlotSem = nullptr;   // freie Slots
static TaskHandle_t i2sConsumerTaskHandle = nullptr;
static TaskHandle_t i2sProducerTaskHandle = nullptr;
// v0.09: Kern fuer die Audio-Tasks. S3 = Kern 1 (wie bisher), ESP32-C3 hat
// nur einen Kern (0), Kern 1 wuerde dort beim Anlegen scheitern.
#if CONFIG_FREERTOS_UNICORE || (portNUM_PROCESSORS < 2)
#define AUDIO_TASK_CORE 0
#else
#define AUDIO_TASK_CORE 1
#endif

static volatile XT_I2S_Class *s_pI2SAudioInstance = nullptr;  // Pointer zur Instanz für Producer Task

/**********************************************************************************************************************/
/* global functions                                                                                                   */
/**********************************************************************************************************************/

// Fixed-point volume: Volume percent 0..100 mapped to Q8.8 (scale = (Volume*256)/100)
void SetVolume(int16_t *Left, int16_t *Right, int16_t Volume)
{
    if (Volume < 0) return;
    if (Volume == 100) return; // no-op fast path
    uint32_t scale = (uint32_t(Volume) * 256u) / 100u; // Q8.8
    int32_t l = (int32_t)(*Left) * (int32_t)scale;
    int32_t r = (int32_t)(*Right) * (int32_t)scale;
    // v0.15: auf den 16-Bit-Bereich begrenzen - bei Volumen ueber 100 % ist das
    // Ergebnis sonst uebergelaufen (lautes Knacken statt Begrenzung)
    *Left = int16_t(std::clamp((l + 128) >> 8, (int32_t)-32768, (int32_t)32767));
    *Right = int16_t(std::clamp((r + 128) >> 8, (int32_t)-32768, (int32_t)32767));
}

/**********************************************************************************************************************/
/* XT_PlayListItem_Class                                                                                              */
/**********************************************************************************************************************/

XT_PlayListItem_Class::XT_PlayListItem_Class()
{
    RepeatForever = false;
    Repeat = 0;
    RepeatIdx = 0;
}

void XT_PlayListItem_Class::NextSample(int16_t *Left, int16_t *Right)
{
}
void XT_PlayListItem_Class::Init()
{
}

/**********************************************************************************************************************/
/* Wave class                                                                                                         */
/**********************************************************************************************************************/
void XT_Wave_Class::NextSample(int16_t *Left, int16_t *Right)
{
}
void XT_Wave_Class::Init(int8_t Note)
{
}

/**********************************************************************************************************************/
/* XT_WAV_Class                                                                                                       */
/**********************************************************************************************************************/

#define DATA_CHUNK_ID 0x61746164
#define FMT_CHUNK_ID 0x20746d66
#define longword(bfr, ofs) (bfr[ofs + 3] << 24 | bfr[ofs + 2] << 16 | bfr[ofs + 1] << 8 | bfr[ofs + 0])

XT_Wav_Class::XT_Wav_Class(const String &name) // Load data from file on SD Card
    : FileName{name}
{
    SamplesBufferIsEmpty = true;
    // Samples/BackSamples werden bewusst NICHT hier angefordert (siehe
    // Kommentar in XT_I2S_Audio.h) - dieser Konstruktor laeuft fuer ALLE
    // Sound-Objekte VOR setup(), also auch vor WiFi.softAP().
    // AllocateBuffers() wird stattdessen explizit aus setup() aufgerufen,
    // NACH dem WLAN-AP-Start.
}

// Siehe ausfuehrliche Begruendung in XT_I2S_Audio.h beim Feld "Samples".
// Holt die beiden 1024-Byte-Puffer vom Heap statt sie als feste Arrays im
// Objekt zu tragen. Gefahrlos mehrfach aufrufbar. malloc() statt new: gibt
// im Fehlerfall nullptr statt eine Exception zu werfen (Arduino-ESP32 baut
// i.d.R. ohne C++-Exceptions).
void XT_Wav_Class::AllocateBuffers()
{
    if (Samples == nullptr)
    {
        Samples = (uint8_t *)malloc(NUM_BYTES_TO_READ_FROM_FILE);
        if (Samples == nullptr)
            Serial.printf("!!! FEHLER: Samples-Puffer (%s) - kein Speicher mehr !!!\n", FileName.c_str());
    }
    if (BackSamples == nullptr)
    {
        BackSamples = (uint8_t *)malloc(NUM_BYTES_TO_READ_FROM_FILE);
        if (BackSamples == nullptr)
            Serial.printf("!!! FEHLER: BackSamples-Puffer (%s) - kein Speicher mehr !!!\n", FileName.c_str());
    }
}

/****** WAV helper methods (improved checks) ****************************************/

bool XT_Wav_Class::ValidWavData(WavHeader_Struct *Wav)
{
    if (memcmp(Wav->RIFFSectionID, "RIFF", 4) != 0)
    {
        Serial.print("Invalid data - Not RIFF format");
        return false;
    }
    if (memcmp(Wav->RiffFormat, "WAVE", 4) != 0)
    {
        Serial.print("Invalid data - Not Wave file");
        return false;
    }
    if (memcmp(Wav->FormatSectionID, "fmt", 3) != 0)
    {
        Serial.print("Invalid data - No format section found");
        return false;
    }
    if (memcmp(Wav->DataSectionID, "data", 4) != 0)
    {
        Serial.print("Invalid data - data section not found");
        return false;
    }
    if (Wav->FormatID != 1)
    {
        Serial.print("Invalid data - format Id must be 1");
        return false;
    }
    if (Wav->FormatSize < 16)
    {
        Serial.print("Invalid data - format section size must be at least 16.");
        return false;
    }
    if ((Wav->NumChannels != 1) && (Wav->NumChannels != 2))
    {
        Serial.print("Invalid data - only mono or stereo permitted.");
        return false;
    }
    if (Wav->SampleRate > 48000)
    {
        Serial.print("Invalid data - Sample rate cannot be greater than 48000");
        return false;
    }
    if ((Wav->BitsPerSample != 8) && (Wav->BitsPerSample != 16))
    {
        Serial.print("Invalid data - Only 8 or 16 bits per sample permitted.");
        return false;
    }
    // additional consistency checks
    uint32_t expectedByteRate = Wav->SampleRate * Wav->NumChannels * (Wav->BitsPerSample / 8);
    if (Wav->ByteRate != expectedByteRate)
    {
        Serial.print("Warning: ByteRate inconsistent with SampleRate/Channels/BitsPerSample");
    }
    return true;
}

void XT_Wav_Class::PrintData(const char *Data, uint8_t NumBytes)
{
    for (uint8_t i = 0; i < NumBytes; i++)
        Serial.print(Data[i]);
    Serial.println();
}

void XT_Wav_Class::DumpWAVHeader(WavHeader_Struct *Wav)
{
    if (memcmp(Wav->RIFFSectionID, "RIFF", 4) != 0)
    {
        Serial.print("Not a RIFF format file - ");
        PrintData(Wav->RIFFSectionID, 4);
        return;
    }
    if (memcmp(Wav->RiffFormat, "WAVE", 4) != 0)
    {
        Serial.print("Not a WAVE file - ");
        PrintData(Wav->RiffFormat, 4);
        return;
    }
    if (memcmp(Wav->FormatSectionID, "fmt", 3) != 0)
    {
        Serial.print("fmt ID not present - ");
        PrintData(Wav->FormatSectionID, 3);
        return;
    }
    if (memcmp(Wav->DataSectionID, "data", 4) != 0)
    {
        Serial.print("data ID not present - ");
        PrintData(Wav->DataSectionID, 4);
        return;
    }
    Serial.println();
    Serial.print("Total size :");
    Serial.println(Wav->Size);
    Serial.print("Format section size :");
    Serial.println(Wav->FormatSize);
    Serial.print("Wave format :");
    Serial.println(Wav->FormatID);
    Serial.print("Channels :");
    Serial.println(Wav->NumChannels);
    Serial.print("Sample Rate :");
    Serial.println(Wav->SampleRate);
    Serial.print("Byte Rate :");
    Serial.println(Wav->ByteRate);
    Serial.print("Block Align :");
    Serial.println(Wav->BlockAlign);
    Serial.print("Bits Per Sample :");
    Serial.println(Wav->BitsPerSample);
    Serial.print("Data Size :");
    Serial.println(Wav->DataSize);
}

bool XT_Wav_Class::OpenWavFile()
{
    if (sdMutex) xSemaphoreTake(sdMutex, portMAX_DELAY);
    // v7.09 Bugfix: falls WavFile von einem frueheren LoadWavFile() noch
    // offen ist (z.B. wenn LoadWavFile() zweimal hintereinander aufgerufen
    // wird, ohne dass dazwischen UnLoadWavFile() lief), hier defensiv erst
    // schliessen - sonst haette man zwei offene Handles auf dieselbe Datei
    // gleichzeitig und verbraucht dabei unnoetig einen weiteren der knappen
    // File-Deskriptoren (siehe max_files in sound_store.cpp).
    if (WavFile) WavFile.close();
    // v0.12: leerer Platz (Sound-Zuordnung "(leer)") - nichts oeffnen
    if (FileName.length() <= 1)
    {
        FileOK = false;
        if (sdMutex) xSemaphoreGive(sdMutex);
        return false;
    }
    WavFile = soundFS().open(FileName); // Flash (LittleFS), siehe sound_store.h
    if (WavFile == false)
    {
        Serial.print("Could not open :");
        Serial.println(FileName);
        FileOK = false;
        if (sdMutex) xSemaphoreGive(sdMutex);
        return false;
    }

    // RIFF-Chunks werden iterativ durchsucht statt starr 44 Byte zu lesen,
    // damit auch WAV-Dateien mit JUNK/LIST/bext-Chunks vor dem fmt-/data-
    // Chunk oder mit erweitertem fmt-Chunk (WAVE_FORMAT_EXTENSIBLE,
    // FormatSize 18/40 statt 16) korrekt eingelesen werden.
    uint8_t riff[12];
    if (WavFile.read(riff, 12) != 12)
    {
        Serial.println("Invalid data - RIFF-Header zu kurz");
        WavFile.close(); FileOK = false; if (sdMutex) xSemaphoreGive(sdMutex); return false;
    }
    memcpy(WavHeader.RIFFSectionID, riff, 4);
    WavHeader.Size = longword(riff, 4);
    memcpy(WavHeader.RiffFormat, riff + 8, 4);
    if (memcmp(WavHeader.RIFFSectionID, "RIFF", 4) != 0)
    {
        Serial.println("Invalid data - Not RIFF format");
        WavFile.close(); FileOK = false; if (sdMutex) xSemaphoreGive(sdMutex); return false;
    }
    if (memcmp(WavHeader.RiffFormat, "WAVE", 4) != 0)
    {
        Serial.println("Invalid data - Not Wave file");
        WavFile.close(); FileOK = false; if (sdMutex) xSemaphoreGive(sdMutex); return false;
    }

    bool haveFmt = false, haveData = false;
    uint32_t dataChunkSize = 0, dataChunkOffset = 0;

    // Bis zu 64 Chunks absuchen (Sicherheitsgrenze gegen defekte/endlose Dateien)
    for (int guard = 0; guard < 64 && !(haveFmt && haveData); ++guard)
    {
        uint8_t chdr[8];
        if (WavFile.read(chdr, 8) != 8) break; // Dateiende erreicht
        uint32_t chunkSize = longword(chdr, 4);

        if (memcmp(chdr, "fmt ", 4) == 0)
        {
            uint8_t fmtBuf[40];
            uint32_t toRead = chunkSize < sizeof(fmtBuf) ? chunkSize : sizeof(fmtBuf);
            if (toRead < 16 || WavFile.read(fmtBuf, toRead) != (int)toRead) break;
            memcpy(WavHeader.FormatSectionID, "fmt", 3);
            WavHeader.FormatSize    = chunkSize; // tatsaechliche Groesse (kann >16 sein, z.B. Extensible)
            WavHeader.FormatID      = fmtBuf[0] | (fmtBuf[1] << 8);
            WavHeader.NumChannels   = fmtBuf[2] | (fmtBuf[3] << 8);
            WavHeader.SampleRate    = longword(fmtBuf, 4);
            WavHeader.ByteRate      = longword(fmtBuf, 8);
            WavHeader.BlockAlign    = fmtBuf[12] | (fmtBuf[13] << 8);
            WavHeader.BitsPerSample = fmtBuf[14] | (fmtBuf[15] << 8);
            if (chunkSize > toRead) WavFile.seek(WavFile.position() + (chunkSize - toRead));
            if (chunkSize & 1) WavFile.seek(WavFile.position() + 1); // Chunks sind wortweise (gerade) ausgerichtet
            haveFmt = true;
        }
        else if (memcmp(chdr, "data", 4) == 0)
        {
            memcpy(WavHeader.DataSectionID, "data", 4);
            dataChunkSize   = chunkSize;
            dataChunkOffset = WavFile.position();
            haveData = true;
            if (!haveFmt) WavFile.seek(WavFile.position() + chunkSize + (chunkSize & 1)); // weitersuchen nach fmt
        }
        else
        {
            // Unbekannter Chunk (z.B. JUNK, LIST, bext, ...) - ueberspringen
            WavFile.seek(WavFile.position() + chunkSize + (chunkSize & 1));
        }
    }

    if (!haveFmt || !haveData)
    {
        Serial.println("Invalid data - fmt/data Chunk nicht gefunden");
        WavFile.close(); FileOK = false; if (sdMutex) xSemaphoreGive(sdMutex); return false;
    }

    WavHeader.DataSize = dataChunkSize;
    DataStart = dataChunkOffset;
    WavFile.seek(DataStart);

    FileOK = true;
    if (sdMutex) xSemaphoreGive(sdMutex);
    return true;
}

void XT_Wav_Class::UnLoadWavFile()
{
    if (sdMutex) xSemaphoreTake(sdMutex, portMAX_DELAY);
    if (WavFile) WavFile.close();
    if (sdMutex) xSemaphoreGive(sdMutex);
}

void XT_Wav_Class::LoadWavFile()
{
    if (OpenWavFile())
    {
        if (ValidWavData(&WavHeader))
        {
            if (g_audioDebug) { DumpWAVHeader(&WavHeader); Serial.println(); }
        }
        else
        {
            Serial.print("Ivalid Wave file header! Filename: ");
            Serial.println(FileName);
            // Mark file as invalid so playback won't attempt to use it
            FileOK = false;
            WavFile.close();
            return;
        }

        SampleRate = WavHeader.SampleRate;
        BytesPerSample = (WavHeader.BitsPerSample / 8) * WavHeader.NumChannels;
        NumChannels = WavHeader.NumChannels;
        Bits8 = (WavHeader.BitsPerSample == 8); // v0.15
        DataSize = WavHeader.DataSize;
        IncreaseBy = float(SampleRate) / SAMPLES_PER_SEC;
        PlayingTime = (1000u * DataSize) / (uint32_t)(SampleRate * BytesPerSample);
        WavFile.seek(DataStart); // Start der eigentlichen PCM-Daten (Punkt 14: nicht mehr fix 44)
        TotalBytesRead = 0; // Clear to no bytes read in so far
        SamplesBufferIsEmpty = true;
        BackReady = false;
        BackRequested = false;

        Speed = 1.0;
        Volume = 100;
    }
}

void XT_Wav_Class::ReadFile()
{
    // Synchroner Lesepfad - wird nur noch als Notfall-Rueckfall in NextSample()
    // benutzt (Hintergrund-Task kam nicht rechtzeitig hinterher), sowie fuer
    // den allerersten Fuellvorgang in Init(). sdMutex wird vom Aufrufer gehalten.
    // Samples ist ein Heap-Pointer (siehe AllocateBuffers()) - Notbremse,
    // falls doch mal vor der Zuteilung oder nach einem fehlgeschlagenen
    // malloc() hierher verzweigt wird.
    if (Samples == nullptr)
    {
        LastNumBytesRead = 0;
        SamplesBufferIsEmpty = true;
        return;
    }
    if (TotalBytesRead >= DataSize)
    {
        LastNumBytesRead = 0;
        SamplesBufferIsEmpty = true;
        return;
    }

    if (TotalBytesRead + NUM_BYTES_TO_READ_FROM_FILE > DataSize)
        LastNumBytesRead = DataSize - TotalBytesRead;
    else
        LastNumBytesRead = NUM_BYTES_TO_READ_FROM_FILE;

    if (sdMutex) xSemaphoreTake(sdMutex, portMAX_DELAY);
    int bytes = WavFile.read(Samples, LastNumBytesRead);
    if (sdMutex) xSemaphoreGive(sdMutex);
    if (bytes <= 0)
    {
        Serial.print("ReadFile: read failed or EOF, bytes=");
        Serial.println(bytes);
        LastNumBytesRead = 0;
        SamplesBufferIsEmpty = true;
    }
    else
    {
        LastNumBytesRead = bytes;
        SamplesDataIdx = 0;
        TotalBytesRead += LastNumBytesRead;
        SamplesBufferIsEmpty = false;
    }
}

// Wird AUSSCHLIESSLICH vom SD-Lese-Task aufgerufen (sdMutex wird dort gehalten).
// Liest den naechsten Block in BackSamples, OHNE den aktuell spielenden
// Front-Puffer (Samples) anzufassen - dadurch kann NextSample() im I2S-Task
// weiterlaufen, waehrend im Hintergrund die naechste Portion von der SD-Karte
// nachgeladen wird (Punkt 2).
void XT_Wav_Class::ReadIntoBack()
{
    // Siehe Kommentar in ReadFile().
    if (BackSamples == nullptr)
    {
        BackNumBytesRead = 0;
        BackReady = true;
        return;
    }
    if (!FileOK || TotalBytesRead >= DataSize)
    {
        BackNumBytesRead = 0;
        BackReady = true;
        return;
    }

    uint32_t toRead = (TotalBytesRead + NUM_BYTES_TO_READ_FROM_FILE > DataSize)
        ? (DataSize - TotalBytesRead) : NUM_BYTES_TO_READ_FROM_FILE;

    int bytes = WavFile.read(BackSamples, toRead);
    if (bytes <= 0)
    {
        BackNumBytesRead = 0;
    }
    else
    {
        BackNumBytesRead = (uint16_t)bytes;
        TotalBytesRead += BackNumBytesRead; // Lese-Cursor sofort weiterschieben (Vorausschau)
    }
    BackReady = true;
}

void XT_Wav_Class::RequestBackFill()
{
    if (!FileOK || BackRequested || BackReady) return;
    if (TotalBytesRead >= DataSize) return;
    BackRequested = true;
    XT_Wav_Class *self = this;
    if (g_sdRefillQueue) xQueueSend(g_sdRefillQueue, &self, 0); // nicht blockierend
}

void XT_Wav_Class::Init()
{
    if (g_audioDebug) { Serial.print("XT_Wav_Class::Init() called for: "); Serial.println(FileName); }
    LastIntCount = 0;
    HavePrev = false; // v0.15: Interpolation beginnt neu
    if (Speed >= 0 && FileOK)
    {
        TotalBytesRead = 0;
        WavFile.seek(DataStart);
        BackReady = false;
        BackRequested = false;
        ReadFile();       // erster Fuellvorgang bleibt synchron (einmalig, unkritisch)
        RequestBackFill(); // naechsten Block schon jetzt im Hintergrund anfordern
    }
    Count = 0;
    SpeedUpCount = 0;
    TimeElapsed = 0;
    TimeLeft = PlayingTime;
}

// v0.15: ein Sample-Paar (L/R) ab Byte-Position Idx aus dem Puffer lesen.
// 8-Bit-WAV ist vorzeichenlos (128 = Mitte) - frueher wurde es wie 16 Bit
// gelesen, heraus kam nur Rauschen.
void XT_Wav_Class::ReadFrame(int64_t Idx, int16_t *L, int16_t *R)
{
    if (Bits8)
    {
        *L = (int16_t)(((int)Samples[Idx] - 128) << 8);
        *R = (NumChannels == 2) ? (int16_t)(((int)Samples[Idx + 1] - 128) << 8) : *L;
        return;
    }
    *L = (int16_t)((uint8_t)Samples[Idx] | ((int16_t)Samples[Idx + 1] << 8));
    *R = (NumChannels == 2) ? (int16_t)((uint8_t)Samples[Idx + 2] | ((int16_t)Samples[Idx + 3] << 8)) : *L;
}

void XT_Wav_Class::NextSample(int16_t *Left, int16_t *Right)
{
    if (!FileOK || SamplesBufferIsEmpty)
    {
        *Left = 0;
        *Right = 0;
        return;
    }

    float step = IncreaseBy * Speed;
    Count += step;
    uint32_t advanceSamples = uint32_t(Count);
    if (advanceSamples > 0)
    {
        Count -= advanceSamples;
        SamplesDataIdx += size_t(advanceSamples) * BytesPerSample;
    }

    // Mindestens ein volles Sample (BytesPerSample Bytes) muss im Puffer
    // verfuegbar sein, nicht nur irgendein Byte - sonst koennen
    // Samples[SamplesDataIdx+1..+3] hinter LastNumBytesRead alte/fremde Daten
    // aus einem frueheren Fuellvorgang lesen (Knackser).
    if (SamplesDataIdx + BytesPerSample > (size_t)LastNumBytesRead)
    {
        // Kein synchrones SD-Warten im Normalfall - der Hintergrund-Task
        // haelt BackSamples i.d.R. schon bereit, dann reicht ein guenstiger
        // memcpy-Tausch. Nur wenn der Task nicht hinterherkam, greift der
        // synchrone Pfad als Notfall-Rueckfall.
        // v0.23: nahtlose Schleife (Idee aus Ziege-One V0.42). Bisher endete
        // der Sound hier mit einem Null-Sample, der Mischer startete ihn erst
        // im naechsten Takt neu und die Interpolation begann von vorn - an
        // der Schleifenstelle fehlten Samples (Knacks/Sprung). Jetzt wird
        // direkt zurueckgespult, der Ueberhang mitgenommen und das erste
        // Sample der Datei im selben Takt an das letzte angeschlossen.
        if (!BackReady && !BackRequested && TotalBytesRead >= DataSize && !Stopping && (RepeatForever || RepeatIdx > 0))
        {
            int64_t carry = SamplesDataIdx - (int64_t)LastNumBytesRead;
            if (!RepeatForever)
                RepeatIdx--;
            if (sdMutex) xSemaphoreTake(sdMutex, portMAX_DELAY);
            WavFile.seek(DataStart);
            if (sdMutex) xSemaphoreGive(sdMutex);
            TotalBytesRead = 0;
            ReadFile();
            SamplesDataIdx = (carry > 0 && carry + BytesPerSample <= (int64_t)LastNumBytesRead) ? carry : 0;
        }
        else if (BackReady)
        {
            // v0.15: den Ueberhang ueber das Pufferende mitnehmen statt bei 0
            // neu anzufangen - bei Speed > 1 (Motor-Drehzahl) gingen sonst an
            // jeder Puffergrenze bis zu einige Samples verloren (Phasensprung,
            // rauer Klang).
            int64_t carry = SamplesDataIdx - (int64_t)LastNumBytesRead;
            memcpy(Samples, BackSamples, BackNumBytesRead);
            LastNumBytesRead = BackNumBytesRead;
            SamplesDataIdx = (carry > 0 && carry + BytesPerSample <= (int64_t)LastNumBytesRead) ? carry : 0;
            SamplesBufferIsEmpty = (LastNumBytesRead == 0);
            BackReady = false;
            BackRequested = false;
        }
        else
        {
            // v0.23: am normalen Dateiende ist nichts mehr nachzuladen - das
            // ist kein Unterlauf (wurde bisher bei jedem Sound-Ende gezaehlt)
            if (TotalBytesRead < DataSize)
                XT_I2S_Class::NoteSdUnderrun();
            ReadFile();
        }

        if (SamplesBufferIsEmpty)
        {
            *Left = 0;
            *Right = 0;
            Playing = false;
            TimeLeft = 0;
            return;
        }
        RequestBackFill(); // gleich den naechsten Block im Hintergrund nachladen
    }

    // v0.15: weiche Umrechnung. Die Ausgabe laeuft fest mit 44,1 kHz; bei
    // anderer Abtastrate der Datei oder Motor-Drehzahl (Speed != 1) wurde
    // bisher das naechstliegende Sample hart wiederholt bzw. uebersprungen
    // (klingt blechern). Jetzt wird linear zwischen dem vorigen und dem
    // aktuellen Quell-Sample interpoliert (ein Sample Verzoegerung, dadurch
    // keine Sonderfaelle an der Puffergrenze). 44,1-kHz-Dateien bei Speed 1
    // laufen weiterhin unveraendert durch (Count bleibt 0).
    if (advanceSamples > 0 || !HavePrev)
    {
        int16_t l, r;
        ReadFrame(SamplesDataIdx, &l, &r);
        if (!HavePrev)                   { PrevL = l; PrevR = r; HavePrev = true; }
        else if (advanceSamples == 1 || SamplesDataIdx < BytesPerSample) { PrevL = CurL; PrevR = CurR; }
        else                             ReadFrame(SamplesDataIdx - BytesPerSample, &PrevL, &PrevR);
        CurL = l;
        CurR = r;
    }
    if (Count > 0.0f)
    {
        *Left  = (int16_t)(PrevL + (int32_t)((CurL - PrevL) * Count));
        *Right = (int16_t)(PrevR + (int32_t)((CurR - PrevR) * Count));
    }
    else
    {
        *Left  = PrevL;
        *Right = PrevR;
    }
    // Volumen wird im Mischer (MixSamples) angewendet, nicht mehr hier

    if (TotalBytesRead >= DataSize && BackNumBytesRead == 0 && !BackReady && SamplesDataIdx + BytesPerSample >= LastNumBytesRead
        && (Stopping || !(RepeatForever || RepeatIdx > 0))) // v0.23: Schleife laeuft oben nahtlos weiter
    {
        Count = 0;
        SamplesDataIdx = 0;
        Playing = false;
        TimeLeft = 0;
        return;
    }

    uint32_t playedBytes = (TotalBytesRead - LastNumBytesRead) + SamplesDataIdx;
    TimeElapsed = (playedBytes * 1000u) / (SampleRate * BytesPerSample);
    TimeLeft = (PlayingTime > TimeElapsed) ? (PlayingTime - TimeElapsed) : 0;
}

/**********************************************************************************************************************/
/* XT_I2S_Class                                                                                                       */
/**********************************************************************************************************************/

// v0.24: Sende-Kanal des neuen I2S-Treibers (nullptr = Start fehlgeschlagen)
static i2s_chan_handle_t s_txChan = nullptr;

XT_I2S_Class::XT_I2S_Class(uint8_t LRCLKPin, uint8_t BCLKPin, uint8_t I2SOutPin, i2s_port_t PassedPortNum)
{
    // v0.24: neuer I2S-Treiber (driver/i2s_std.h) statt des alten driver/i2s.h.
    // ESP-IDF 6.0 entfernt den alten Treiber ganz. Auf dem klassischen ESP32
    // brachte er ausserdem den alten ADC-Treiber mit (Konflikt mit analogRead,
    // Bootschleife der Sound-Basis v7.32-v7.34). Einstellungen wie vorher:
    // Master, nur Senden, Philips-I2S, 16 Bit Stereo, SAMPLES_PER_SEC,
    // DMA 8 x 256 Frames, Stille wenn nichts nachkommt (auto_clear).
    // Kein MCLK-Ausgang (I2S_GPIO_UNUSED): MAX98357A und PCM5102A (SCK auf
    // GND) brauchen keinen, GPIO0 bleibt frei (Strapping-Pin/BOOT-Taste).
    PortNum = PassedPortNum;
    PinBclk = BCLKPin;
    PinWs = LRCLKPin;
    PinDout = I2SOutPin;

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(PortNum, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 8;
    chan_cfg.dma_frame_num = 256;
    chan_cfg.auto_clear = true;
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLES_PER_SEC),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)BCLKPin,
            .ws = (gpio_num_t)LRCLKPin,
            .dout = (gpio_num_t)I2SOutPin,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
#if SOC_I2S_HW_VERSION_2
    std_cfg.slot_cfg.left_align = false; // wie der alte Treiber (bei 16 Bit ohne Wirkung)
#endif
    if (i2s_new_channel(&chan_cfg, &s_txChan, NULL) == ESP_OK)
    {
        if (i2s_channel_init_std_mode(s_txChan, &std_cfg) != ESP_OK || i2s_channel_enable(s_txChan) != ESP_OK)
        {
            i2s_del_channel(s_txChan);
            s_txChan = nullptr;
        }
    }

    // init ringbuffer synchronization primitives and start consumer task
		taskENTER_CRITICAL(&s_ringInitMux);
		if (ringMutex == nullptr) ringMutex = xSemaphoreCreateMutex();
		if (slotCountSem == nullptr) slotCountSem = xSemaphoreCreateCounting(RING_SLOTS, 0);
		if (freeSlotSem == nullptr) freeSlotSem = xSemaphoreCreateCounting(RING_SLOTS, RING_SLOTS);
		// Punkt 1: Playlist-Mutex (rekursiv, siehe PlaylistLockGuard)
		if (playlistMutex == nullptr) playlistMutex = xSemaphoreCreateRecursiveMutex();
		// Punkt 2: SD-Zugriffs-Mutex + Nachlade-Queue fuer den Hintergrund-Task
		if (sdMutex == nullptr) sdMutex = xSemaphoreCreateMutex();
		if (g_sdRefillQueue == nullptr) g_sdRefillQueue = xQueueCreate(16, sizeof(XT_Wav_Class*));
		taskEXIT_CRITICAL(&s_ringInitMux);

    // Der dritte Hintergrund-Task ("SDReader") wird bewusst NICHT hier im
    // Konstruktor des globalen I2SAudio-Objekts gestartet, obwohl die
    // Semaphoren/Queue oben schon hier angelegt werden - der Konstruktor
    // laeuft als C++-Statik-Initialisierer VOR app_main()/setup(), also
    // bevor Arduino-Core, NVS und der WiFi-Treiber initialisiert sind, und
    // ein zusaetzlicher 4-KB-Stack-Task an dieser Stelle kann WiFi.softAP()
    // zum Scheitern bringen. Der Start dieses Tasks ist daher in
    // StartSdReaderTask() ausgelagert und wird von setup() erst NACH dem
    // WLAN-AP-Start aufgerufen (siehe ESP32-RC-Sound.ino) - funktional
    // aendert sich nichts, da der Task ohnehin erst gebraucht wird, sobald
    // tatsaechlich ein Sound abgespielt wird (fruehestens 5s nach dem
    // Booten, siehe loop()), nur der Zeitpunkt des Task-Starts verschiebt
    // sich hinter die kritische WLAN-Initialisierungsphase.

    // Speichere Instanz-Pointer für Producer Task
    s_pI2SAudioInstance = this;

    if (i2sConsumerTaskHandle == nullptr)
    {
        // Stack: SOUND_TASK_STACK (8 KB)
        xTaskCreatePinnedToCore(
            [](void *param) {
                // Consumer task lambda wrapper
                size_t bytesWritten = 0;
                for (;;)
                {
                    // Warte auf belegten Slot
                    if (xSemaphoreTake(slotCountSem, portMAX_DELAY) == pdTRUE)
                    {
                        uint32_t idx;
                        // kurz kritischer Abschnitt um Tail zu holen und atomar zu inkrementieren
                        xSemaphoreTake(ringMutex, portMAX_DELAY);
                        idx = ringTail & (RING_SLOTS - 1);
                        // Note: Do NOT advance tail here; advance after successful write to I2S to avoid losing slot on failure
                        xSemaphoreGive(ringMutex);

                        // Schreib direkt aus ringBuffer[idx]
                        bytesWritten = 0;
                        esp_err_t res = s_txChan ? i2s_channel_write(s_txChan, (const void*)ringBuffer[idx], SLOT_BYTES, &bytesWritten, 100) : ESP_ERR_INVALID_STATE;
                        // v0.20: Schreibfehler nur einmal pro Fehlerserie melden
                        // (vorher eine Zeile je Block, Dauerlauf im Log) und
                        // danach kurz pausieren statt sofort weiterzuschreiben.
                        static uint32_t s_i2sFailCount = 0;
                        if (res != ESP_OK || bytesWritten != SLOT_BYTES)
                        {
                            if (s_i2sFailCount++ == 0)
                            {
                                Serial.print("i2s_channel_write fehlgeschlagen oder unvollstaendig, res=");
                                Serial.print((int)res);
                                Serial.print(" bytesWritten=");
                                Serial.println(bytesWritten);
                            }
                        }
                        else if (s_i2sFailCount != 0)
                        {
                            Serial.print("i2s_channel_write wieder ok nach Fehlern: ");
                            Serial.println(s_i2sFailCount);
                            s_i2sFailCount = 0;
                        }

                        // Slot freigeben und Tail-Index jetzt atomar inkrementieren
                        xSemaphoreTake(ringMutex, portMAX_DELAY);
                        ringTail = (ringTail + 1) & (RING_SLOTS - 1);
                        xSemaphoreGive(ringMutex);

                        xSemaphoreGive(freeSlotSem);
                        if (s_i2sFailCount != 0) vTaskDelay(pdMS_TO_TICKS(10));
                    }
                }
            },
            "I2SConsumer",
            SOUND_TASK_STACK,
            nullptr,
            2,
            &i2sConsumerTaskHandle,
            AUDIO_TASK_CORE);
    }

    // Producer Task: Füllt kontinuierlich den Ringbuffer
    if (i2sProducerTaskHandle == nullptr)
    {
        xTaskCreatePinnedToCore(
            [](void *param) {
                // Producer task - füllt kontinuierlich den Ringbuffer
                for (;;)
                {
                    if (s_pI2SAudioInstance != nullptr)
                    {
                        ((XT_I2S_Class*)s_pI2SAudioInstance)->FillBuffer();
                    }
                    // Yield kurz, damit Consumer Task auch ausführen kann
                    // 1ms delay für optimale Balance zwischen Producer und Consumer
                    vTaskDelay(pdMS_TO_TICKS(1));
                }
            },
            "I2SProducer",
            SOUND_TASK_STACK,
            nullptr,
            2,
            &i2sProducerTaskHandle,
            AUDIO_TASK_CORE);
    }
}

XT_I2S_Class::~XT_I2S_Class()
{
    // stop consumer task
    if (i2sConsumerTaskHandle != nullptr)
    {
        vTaskDelete(i2sConsumerTaskHandle);
        i2sConsumerTaskHandle = nullptr;
    }

    // stop producer task
    if (i2sProducerTaskHandle != nullptr)
    {
        vTaskDelete(i2sProducerTaskHandle);
        i2sProducerTaskHandle = nullptr;
    }

    if (ringMutex) { vSemaphoreDelete(ringMutex); ringMutex = nullptr; }
    if (slotCountSem) { vSemaphoreDelete(slotCountSem); slotCountSem = nullptr; }
    if (freeSlotSem) { vSemaphoreDelete(freeSlotSem); freeSlotSem = nullptr; }

    // SD-Lese-Task stoppen (Punkt 2)
    if (sdReaderTaskHandle != nullptr) { vTaskDelete(sdReaderTaskHandle); sdReaderTaskHandle = nullptr; }
    if (g_sdRefillQueue) { vQueueDelete(g_sdRefillQueue); g_sdRefillQueue = nullptr; }
    if (sdMutex) { vSemaphoreDelete(sdMutex); sdMutex = nullptr; }
    if (playlistMutex) { vSemaphoreDelete(playlistMutex); playlistMutex = nullptr; }

    s_pI2SAudioInstance = nullptr;

    if (s_txChan) // Free resources
    {
        i2s_channel_disable(s_txChan);
        i2s_del_channel(s_txChan);
        s_txChan = nullptr;
    }
}

/**********************************************************************************************************************/
/* Playlist / playback control (unmodified)                                                                            */
/**********************************************************************************************************************/

void XT_I2S_Class::Play(XT_PlayListItem_Class *Sound)
{
    Play(Sound, true, -1);
}

void XT_I2S_Class::Play(XT_PlayListItem_Class *Sound, bool Mix)
{
    Play(Sound, Mix, -1);
}

void XT_I2S_Class::Play(XT_PlayListItem_Class *Sound, bool Mix, int16_t TheVolume)
{
    // Debug-Ausgaben VOR dem Lock (betreffen nicht die Playlist-Zeiger) und
    // hinter einem Schalter statt bei jedem einzelnen Play()-Aufruf
    // unbedingt auf Serial zu schreiben - sonst haelt der Playlist-Mutex
    // laenger als noetig, und bei haeufigen Sound-Triggern (z.B.
    // Tippbetrieb) haeuft sich unnoetige Serial-Last an.
    if (g_audioDebug) {
        Serial.print("Play() called for item: "); Serial.println((uintptr_t)Sound);
        XT_Wav_Class *wav = dynamic_cast<XT_Wav_Class *>(reinterpret_cast<XT_Wav_Class *>(Sound));
        if (wav != nullptr) {
            Serial.print("  WAV FileName: ");
            Serial.println(wav->FileName);
            Serial.print("  WAV FileOK: "); Serial.println(wav->FileOK);
        }
    }

    PlaylistLockGuard lock; // Punkt 1: schuetzt gegen den I2SProducer-Task (MixSamples)
    if (AlreadyPlaying(Sound))
        RemoveFromPlayList(Sound);
    if (Mix == false)
        StopAllSounds();

    Sound->NewSound = true;
    Sound->Stopping = false; // v0.23: evtl. laufendes Ausblenden abbrechen
    Sound->FadeLeft = 0;
    Sound->RepeatIdx = Sound->Repeat;
    if (TheVolume >= 0)
        Sound->Volume = TheVolume;

    Sound->Init();

    if (FirstPlayListItem == nullptr)
    {
        FirstPlayListItem = Sound;
        LastPlayListItem = Sound;
    }
    else
    {
        LastPlayListItem->NextItem = Sound;
        Sound->PreviousItem = LastPlayListItem;
        LastPlayListItem = Sound;
    }
    Sound->Playing = true;
}

void XT_I2S_Class::RemoveFromPlayList(XT_PlayListItem_Class *ItemToRemove)
{
    PlaylistLockGuard lock;
    if (ItemToRemove->PreviousItem != nullptr)
        ItemToRemove->PreviousItem->NextItem = ItemToRemove->NextItem;
    else
        FirstPlayListItem = ItemToRemove->NextItem;
    if (ItemToRemove->NextItem != nullptr)
        ItemToRemove->NextItem->PreviousItem = ItemToRemove->PreviousItem;
    else
        LastPlayListItem = ItemToRemove->PreviousItem;

    ItemToRemove->PreviousItem = nullptr;
    ItemToRemove->NextItem = nullptr;
}

bool XT_I2S_Class::AlreadyPlaying(XT_PlayListItem_Class *Item)
{
    PlaylistLockGuard lock;
    XT_PlayListItem_Class *PlayItem;
    PlayItem = FirstPlayListItem;
    while (PlayItem != nullptr)
    {
        if (PlayItem == Item)
            return true;
        PlayItem = PlayItem->NextItem;
    }
    return false;
}

void XT_I2S_Class::StopAllSounds()
{
    PlaylistLockGuard lock;
    XT_PlayListItem_Class *PlayItem;
    PlayItem = FirstPlayListItem;
    while (PlayItem != nullptr)
    {
        PlayItem->Playing = false;
        RemoveFromPlayList(PlayItem);
        PlayItem = FirstPlayListItem;
    }
    FirstPlayListItem = nullptr;
}

void XT_I2S_Class::Stop(XT_PlayListItem_Class *Sound)
{
    PlaylistLockGuard lock;
    Sound->Playing = false;
    // Sound koennte bereits selbst aus der Playliste entfernt worden sein
    // (z.B. kurzer Tipp-Sound, der von selbst zu Ende gespielt hat, bevor
    // der Taster losgelassen wird -> handleSound() ruft Stop() dann ein
    // zweites Mal auf). Ohne diese Pruefung wuerden RemoveFromPlayList()'s
    // Faelle "PreviousItem/NextItem == nullptr" faelschlich als "einziger
    // Listeneintrag" interpretiert und FirstPlayListItem/LastPlayListItem
    // bedingungslos auf nullptr gesetzt - das kappt die gesamte aktive
    // Playliste (u.a. den Motorsound) unabhaengig vom tatsaechlichen
    // Listeninhalt. Nur entfernen, wenn der Sound wirklich noch verlinkt ist.
    if (AlreadyPlaying(Sound))
        RemoveFromPlayList(Sound);
    Sound->Stopping = false;
    Sound->FadeLeft = 0;
}

// v0.23: Sound weich ausblenden (Idee aus Ziege-One V0.42). Statt den Ton
// mitten in der Welle abzuschneiden (hoerbares Knacken), regelt der Mischer
// die Lautstaerke ueber FADE_SAMPLES (ca. 6 ms) auf 0 und nimmt den Sound
// erst dann aus der Playliste. Playing bleibt bis dahin true - wer danach
// auf !Playing wartet (z.B. Abstell-Sound, UnLoadWavFile), wartet die 6 ms mit.
// Wiederholungen werden dabei nicht mehr gestartet.
void XT_I2S_Class::StopFade(XT_PlayListItem_Class *Sound)
{
    PlaylistLockGuard lock;
    if (!Sound->Playing || !AlreadyPlaying(Sound))
    {
        Stop(Sound);
        return;
    }
    if (!Sound->Stopping)
    {
        Sound->FadeLeft = FADE_SAMPLES;
        Sound->Stopping = true;
    }
}

// Vor einem gewollten Neustart (RC_Common rc_restart.h): alle laufenden
// Sounds wie StopFade() weich ausblenden, damit es beim Neustart nicht knackt.
void XT_I2S_Class::FadeAllSounds()
{
    PlaylistLockGuard lock;
    for (XT_PlayListItem_Class *p = FirstPlayListItem; p != nullptr; p = p->NextItem)
    {
        if (p->Playing && !p->Stopping)
        {
            p->FadeLeft = FADE_SAMPLES;
            p->Stopping = true;
        }
    }
}

int16_t CheckTopBottomedOut(int32_t Sample)
{
    if (Sample > 32767)
        return 32767;
    if (Sample < -32768)
        return -32768;
    return Sample;
}

// ── Diagnose-Zaehler (Punkt 2/16) ────────────────────────────────────────
void XT_I2S_Class::NoteSdUnderrun() { s_sdUnderrunCount++; }
uint32_t XT_I2S_Class::GetSdUnderrunCount() { return s_sdUnderrunCount; }

// SD-Lese-Task wird hier gestartet statt im Konstruktor - aufgerufen von
// setup() erst NACH dem WLAN-AP-Start (siehe Kommentar am Konstruktor
// weiter oben). sdMutex/g_sdRefillQueue selbst bleiben im Konstruktor
// angelegt (unkritisch klein) - nur der eigentliche Task (8 KB Stack,
// laeuft sofort aktiv) startet spaeter. Idempotent (Handle-Check), falls
// versehentlich mehrfach aufgerufen.
void XT_I2S_Class::StartSdReaderTask()
{
    if (sdReaderTaskHandle == nullptr)
    {
        xTaskCreatePinnedToCore(sdReaderTaskFn, "SDReader", SOUND_TASK_STACK, nullptr, 1, &sdReaderTaskHandle, AUDIO_TASK_CORE);
    }
}



uint32_t XT_I2S_Class::MixSamples()
{
    PlaylistLockGuard lock; // Punkt 1: unkritisch jetzt, da NextSample() dank Punkt 2
                             // nicht mehr synchron auf die SD-Karte wartet (kurze Sperrzeit)
    XT_PlayListItem_Class *PlayItem, *NextPlayItem;
    uint32_t MixedSample;
    int16_t LeftSample, RightSample;
    int32_t LeftMix, RightMix;
		int activeSources = 0;

    PlayItem = FirstPlayListItem;
    LeftMix = 0;
    RightMix = 0;
    while (PlayItem != nullptr)
    {
        if (PlayItem->Playing)
        {
            PlayItem->NextSample(&LeftSample, &RightSample);
            if (PlayItem->Filter != 0)
                PlayItem->Filter->FilterWave(&LeftSample, &RightSample);
            // v0.15: Volumen hier in 32 Bit anwenden (vorher zweimal SetVolume():
            // in NextSample() und hier, jeweils mit 16-Bit-Ueberlauf). Die
            // gewohnte Lautstaerke-Kurve bleibt gleich (Volumen wirkt
            // quadratisch: 50 % -> 25 %, 100 % -> 100 %, 200 % -> 400 %),
            // Uebersteuerung faengt jetzt der Begrenzer unten sauber ab.
            {
                int32_t vol = (PlayItem->Volume < 0) ? 100 : PlayItem->Volume; // < 0 = unveraendert (wie SetVolume)
                int64_t vol2 = vol * vol;
                int64_t div = 10000;
                if (PlayItem->Stopping) // v0.23: Ausblenden (linear auf 0)
                {
                    vol2 *= PlayItem->FadeLeft;
                    div *= FADE_SAMPLES;
                    if (PlayItem->FadeLeft > 0)
                        PlayItem->FadeLeft--;
                    if (PlayItem->FadeLeft == 0)
                        PlayItem->Playing = false;
                }
                LeftMix  += (int32_t)(((int64_t)LeftSample  * vol2) / div);
                RightMix += (int32_t)(((int64_t)RightSample * vol2) / div);
            }
						activeSources++;
        }

        NextPlayItem = PlayItem->NextItem;
        if (PlayItem->Playing == false)
        {
            if (PlayItem->Stopping) // v0.23: Ausblenden fertig -> entfernen, keine Wiederholung
            {
                RemoveFromPlayList(PlayItem);
                PlayItem->Stopping = false;
                PlayItem->FadeLeft = 0;
            }
            else if (PlayItem->RepeatForever)
            {
                PlayItem->Init();
                PlayItem->Playing = true;
            }
            else
            {
                if (PlayItem->RepeatIdx > 0)
                {
                    PlayItem->RepeatIdx--;
                    PlayItem->Init();
                    PlayItem->Playing = true;
                }
                else
                    RemoveFromPlayList(PlayItem);
            }
        }
        PlayItem = NextPlayItem;
    }

    // v0.15: Begrenzer statt ApplyCompressor(). Der alte "Kompressor" hat jedes
    // einzelne Sample ueber 12000 (ca. -9 dBFS) abgeknickt - das ist ein
    // Verzerrer, keine Kompression. Jetzt bleibt alles unterhalb der
    // Vollaussteuerung unveraendert. Erst wenn der Mix (mehrere Sounds
    // gleichzeitig, Volumen ueber 100 %) ueber den Rand ginge, wird die
    // Gesamtlautstaerke sofort abgesenkt und in ca. 80 ms weich wieder
    // angehoben.
    static float limGain = 1.0f;
    const float LIM_CEIL = 32000.0f;
    const float LIM_RELEASE = 0.000283f; // 1 - exp(-1 / (0,08 s * 44100))
    limGain += (1.0f - limGain) * LIM_RELEASE;
    float peak = (float)std::max(std::abs(LeftMix), std::abs(RightMix));
    if (peak * limGain > LIM_CEIL)
        limGain = LIM_CEIL / peak;
    int16_t OutLeft  = CheckTopBottomedOut((int32_t)lrintf(LeftMix * limGain));
    int16_t OutRight = CheckTopBottomedOut((int32_t)lrintf(RightMix * limGain));

    // v0.15: beide Kanaele auf 16 Bit maskieren. Ein negatives RightMix ist als
    // int32 vorzeichenerweitert (0xFFFFxxxx) und hat per ODER die obere
    // Haelfte (den anderen Kanal) bei jedem negativen Sample auf -1 gesetzt -
    // hoerbare Verzerrung.
    MixedSample = ((uint32_t)(uint16_t)OutLeft << 16) | (uint16_t)OutRight;
    return MixedSample;
}


/**********************************************************************************************************************/
/* Ringbuffer helper functions                                                                                         */
/**********************************************************************************************************************/

// Schreibe kompletten Slot (bytes == SLOT_BYTES) in Ring.
// waitTicks == 0 -> non-blocking, sofort false wenn kein freier Slot
bool RingWriteSlot(const void *src, size_t bytes, TickType_t waitTicks = pdMS_TO_TICKS(50))
{
    if (bytes != SLOT_BYTES) return false;
    // try to take a free slot
    if (waitTicks == 0)
    {
        if (xSemaphoreTake(freeSlotSem, 0) != pdTRUE) return false;
    }
    else
    {
        if (xSemaphoreTake(freeSlotSem, waitTicks) != pdTRUE) return false;
    }

    // reserve index but DO NOT advance head until copy finished
    uint32_t idx;
    xSemaphoreTake(ringMutex, portMAX_DELAY);
    idx = ringHead & (RING_SLOTS - 1);
    // temporarily mark slot reserved by incrementing a local headReserve variable (we'll commit after memcpy)
    uint32_t nextHead = (ringHead + 1) & (RING_SLOTS - 1);
    // do not write ringHead yet, to avoid marking slot as available for consumer before data copied
    xSemaphoreGive(ringMutex);

    // copy data into reserved slot
    memcpy((void*)ringBuffer[idx], src, SLOT_BYTES);

    // commit the head index so consumer can see the slot
    xSemaphoreTake(ringMutex, portMAX_DELAY);
    ringHead = nextHead;
    xSemaphoreGive(ringMutex);

    xSemaphoreGive(slotCountSem);
    return true;
}

/**********************************************************************************************************************/
/* FillBuffer: Producer-seite (schreibt einen Slot in den Ring)                                                       */
/* Hinweis: Fülle häufiger oder starte einen Producer-Task, falls kontinuierliche Produktion nötig                     */
/**********************************************************************************************************************/
void XT_I2S_Class::FillBuffer()
{
    // v0.20: Puffer fest im RAM statt 512 Byte auf dem Task-Stack.
    // FillBuffer() laeuft nur im I2SProducer-Task, daher reicht ein Puffer.
    static uint32_t tmpSlot[SLOT_WORDS];

    for (size_t i = 0; i < SLOT_WORDS; ++i)
    {
        tmpSlot[i] = MixSamples();
    }

    // Schreibe kompletten Slot (blockierend mit Timeout)
    bool ok = RingWriteSlot(tmpSlot, SLOT_BYTES, pdMS_TO_TICKS(100));
    // v0.20: Meldung nur einmal pro Serie (vorher Dauerlauf im Log)
    static uint32_t s_dropCount = 0;
    if (!ok)
    {
        if (s_dropCount++ == 0) Serial.println("FillBuffer: no free slot, dropping buffer");
    }
    else if (s_dropCount != 0)
    {
        Serial.print("FillBuffer: wieder ok, verworfen: ");
        Serial.println(s_dropCount);
        s_dropCount = 0;
    }
}