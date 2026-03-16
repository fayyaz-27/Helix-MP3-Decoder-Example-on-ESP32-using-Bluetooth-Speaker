// Author: Fayyaz Shaikh
// Program: Helix MP3 Decoder Example using Bluetooth Speaker


#include "BluetoothA2DPSource.h"
#include "MP3DecoderHelix.h"
#include "SPIFFS.h"
#include "SD.h"
#include "SPI.h"

using namespace libhelix;

BluetoothA2DPSource a2dp_source;

// SD Card SPI pins
#define SD_MOSI 23
#define SD_MISO 19
#define SD_SCK  18
#define SD_CS   5

// PCM buffer
#define PCM_BUFFER_SIZE 4608
int16_t pcm_buffer[PCM_BUFFER_SIZE];
volatile int pcm_read_pos = 0;
volatile int pcm_write_pos = 0;
volatile int pcm_samples = 0;

File mp3File;
bool decoding = false;

//  PLAYLIST 
const char *playlist[] = {
  "/track1.mp3",
  "/track2.mp3",
  "/track3.mp3",
  "/track4.mp3"
};

const int PLAYLIST_SIZE = sizeof(playlist) / sizeof(playlist[0]);
int currentTrack = 0;

// Custom decoder
class MyMP3Decoder : public MP3DecoderHelix {
public:
  void setPCMCallback(void (*callback)(MP3FrameInfo &info, int16_t *pcm, size_t len, void *caller_data)) {
    pcmCallback = callback;
  }
};

MyMP3Decoder mp3decoder;

//  MP3 CALLBACK 
void mp3DataCallback(MP3FrameInfo &info, int16_t *pcm_data, size_t len, void *caller_data) {
  static bool printed = false;
  if (!printed) {
    Serial.printf("MP3 Sample Rate: %d Hz, Channels: %d\n",
                  info.samprate, info.nChans);
    printed = true;
  }

  for (size_t i = 0; i < len; i++) {
    if (pcm_samples < PCM_BUFFER_SIZE) {
      pcm_buffer[pcm_write_pos] = pcm_data[i];
      pcm_write_pos = (pcm_write_pos + 1) % PCM_BUFFER_SIZE;
      pcm_samples++;
    }
  }
}

//  BLUETOOTH AUDIO CALLBACK 
int32_t get_sound_data(Frame *frame, int32_t frame_count) {
  if (!decoding) return 0;

  int32_t samples_provided = 0;

  for (int i = 0; i < frame_count; i++) {
    if (pcm_samples >= 2) {
      frame[i].channel1 = pcm_buffer[pcm_read_pos];
      pcm_read_pos = (pcm_read_pos + 1) % PCM_BUFFER_SIZE;

      frame[i].channel2 = pcm_buffer[pcm_read_pos];
      pcm_read_pos = (pcm_read_pos + 1) % PCM_BUFFER_SIZE;

      pcm_samples -= 2;
      samples_provided++;
    } else {
      break;
    }
  }

  return samples_provided;
}

//  OPEN NEXT TRACK 
void openNextTrack() {
  if (mp3File) mp3File.close();

  Serial.printf("\n Playing: %s\n", playlist[currentTrack]);

  mp3File = SD.open(playlist[currentTrack], "r");
  if (!mp3File) {
    Serial.println(" Failed to open file");
    return;
  }

  pcm_read_pos = 0;
  pcm_write_pos = 0;
  pcm_samples = 0;

  mp3decoder.begin();

  currentTrack = (currentTrack + 1) % PLAYLIST_SIZE;
}

//  SETUP 
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\nESP32 BT MP3 Playlist Player");

  SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS)) {
    Serial.println("SD CARD FAIL!");
    return;
  }
  Serial.println("SD card initialized");

  if (!SPIFFS.begin(true)) {
    Serial.println("SPIFFS FAIL!");
    return;
  }

  mp3decoder.setPCMCallback(mp3DataCallback);

  a2dp_source.start("DJBT369", get_sound_data);
  Serial.println("Connecting Bluetooth...");

  while (!a2dp_source.is_connected()) {
    delay(100);
  }

  Serial.println("CONNECTED!");
  decoding = true;

  openNextTrack();
}

//  LOOP 
void loop() {
  if (!decoding) return;

  if (mp3File && mp3File.available()) {
    uint8_t buffer[512];
    int bytesRead = mp3File.read(buffer, sizeof(buffer));
    if (bytesRead > 0) {
      mp3decoder.write(buffer, bytesRead);
    }

    delay(pcm_samples < PCM_BUFFER_SIZE / 2 ? 1 : 10);
  } else {
    Serial.println(" Track finished");
    mp3decoder.end();
    delay(200);
    openNextTrack();
  }
}
