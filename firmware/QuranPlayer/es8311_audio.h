#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <driver/i2s_std.h>
#include <AudioOutput.h>

// Official Waveshare ESP32-S3-ePaper-1.54 ES8311 Audio Codec Pins
static constexpr int PIN_AUDIO_PWR  = 42; // ACTIVE LOW (0 = codec rail ON, 1 = OFF)
static constexpr int PIN_AUDIO_PA   = 46; // Speaker Power Amp enable (1 = ON, 0 = OFF)
static constexpr int PIN_I2C_SDA    = 47;
static constexpr int PIN_I2C_SCL    = 48;
static constexpr int PIN_I2S_MCLK   = 14;
static constexpr int PIN_I2S_BCLK   = 15;
static constexpr int PIN_I2S_WS     = 38;
static constexpr int PIN_I2S_DOUT   = 45;
static constexpr uint8_t ES8311_ADDR = 0x18;

// External abort & pause flags owned by main.cpp
extern volatile bool abortAudioFlag;
extern volatile bool audioPaused;

class AudioOutputES8311 : public AudioOutput {
public:
    AudioOutputES8311() {
        hertz = 44100;
        channels = 2;
        volReg = 0xA8; // Gentle default hardware volume (0x00..0xBF)
    }
    ~AudioOutputES8311() override { stop(); }

    bool SetRate(int hz) override {
        hertz = hz;
        if (i2sOn && hz > 0 && txChan) {
            i2s_std_clk_config_t clk = I2S_STD_CLK_DEFAULT_CONFIG((uint32_t)hz);
            clk.mclk_multiple = I2S_MCLK_MULTIPLE_256;
            i2s_channel_disable(txChan);
            i2s_channel_reconfig_std_clock(txChan, &clk);
            i2s_channel_enable(txChan);
        }
        return true;
    }

    bool SetChannels(int ch) override {
        if (ch < 1 || ch > 2) return false;
        channels = ch;
        return true;
    }

    // f in 0.0..1.0 -> maps cleanly onto ES8311 hardware DAC volume (0x00..0xBE)
    bool SetGain(float f) override {
        if (f < 0.0f) f = 0.0f;
        if (f > 2.0f) f = 2.0f;            // 1.0 = chip max; 1.0..2.0 = extra digital boost
        float hw = (f > 1.0f) ? 1.0f : f;
        volReg = (hw <= 0.01f) ? 0x00 : (uint8_t)(0x78 + hw * (0xBE - 0x78));
        AudioOutput::SetGain(f);
        if (i2sOn && !paused) {
            writeReg(0x32, volReg);
            digitalWrite(PIN_AUDIO_PA, volReg > 0 ? HIGH : LOW);
        }
        return true;
    }

    void setPaused(bool p) {
        if (paused == p) return;
        paused = p;
        if (!i2sOn) return;
        if (paused) {
            digitalWrite(PIN_AUDIO_PA, LOW);
            writeReg(0x31, 0x60); // Soft mute DAC
            if (txChan) i2s_channel_disable(txChan);
        } else {
            if (txChan) i2s_channel_enable(txChan);
            writeReg(0x31, 0x00);
            writeReg(0x32, volReg);
            if (paEnabled && volReg > 0) digitalWrite(PIN_AUDIO_PA, HIGH);
        }
    }

    bool begin() override {
        if (i2sOn) return true;
        batchHead = batchTail = 0;
        paused = false;
        paEnabled = false;

        // Power up audio rail (active-LOW), keep speaker PA off until first sample
        pinMode(PIN_AUDIO_PA, OUTPUT);
        digitalWrite(PIN_AUDIO_PA, LOW);
        pinMode(PIN_AUDIO_PWR, OUTPUT);
        digitalWrite(PIN_AUDIO_PWR, LOW);
        delay(25);

        // Start I2S0 master (new std driver) with MCLK = 256 * Fs so ES8311 locks cleanly
        i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
        chan_cfg.dma_desc_num = 8;
        chan_cfg.dma_frame_num = 256;
        chan_cfg.auto_clear = true;
        if (i2s_new_channel(&chan_cfg, &txChan, nullptr) != ESP_OK) {
            txChan = nullptr;
            digitalWrite(PIN_AUDIO_PWR, HIGH);
            return false;
        }

        i2s_std_config_t std_cfg = {};
        std_cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG((uint32_t)(hertz ? hertz : 44100));
        std_cfg.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
        std_cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
        std_cfg.gpio_cfg.mclk = (gpio_num_t)PIN_I2S_MCLK;
        std_cfg.gpio_cfg.bclk = (gpio_num_t)PIN_I2S_BCLK;
        std_cfg.gpio_cfg.ws   = (gpio_num_t)PIN_I2S_WS;
        std_cfg.gpio_cfg.dout = (gpio_num_t)PIN_I2S_DOUT;
        std_cfg.gpio_cfg.din  = I2S_GPIO_UNUSED;

        if (i2s_channel_init_std_mode(txChan, &std_cfg) != ESP_OK ||
            i2s_channel_enable(txChan) != ESP_OK) {
            i2s_del_channel(txChan);
            txChan = nullptr;
            digitalWrite(PIN_AUDIO_PWR, HIGH);
            return false;
        }

        if (!initES8311()) {
            i2s_channel_disable(txChan);
            i2s_del_channel(txChan);
            txChan = nullptr;
            digitalWrite(PIN_AUDIO_PWR, HIGH);
            return false;
        }

        i2sOn = true;
        return true;
    }

    bool ConsumeSample(int16_t sample[2]) override {
        if (!i2sOn || abortAudioFlag) return false;

        if (audioPaused) {
            setPaused(true);
            while (audioPaused && !abortAudioFlag) {
                vTaskDelay(pdMS_TO_TICKS(20));
            }
            if (abortAudioFlag) return false;
            setPaused(false);
        }

        if (!paEnabled) {
            paEnabled = true;
            if (volReg > 0) digitalWrite(PIN_AUDIO_PA, HIGH);
        }

        if (batchTail >= BATCH_LEN) {
            if (!flushBatch()) return false;
        }

        int16_t ms[2] = { sample[0], sample[1] };
        MakeSampleStereo16(ms);
        // Pack 16-bit L + R into 32-bit word for I2S standard stereo
        batch[batchTail++] = ((uint32_t)(uint16_t)ms[RIGHTCHANNEL] << 16) | (uint16_t)ms[LEFTCHANNEL];

        if (batchTail >= BATCH_LEN) {
            flushBatch();
        }
        return true;
    }

    bool stop() override {
        if (!i2sOn) {
            digitalWrite(PIN_AUDIO_PA, LOW);
            digitalWrite(PIN_AUDIO_PWR, HIGH);
            return false;
        }
        paEnabled = false;
        paused = false;
        digitalWrite(PIN_AUDIO_PA, LOW);
        writeReg(0x31, 0x60);
        writeReg(0x32, 0x00);
        writeReg(0x00, 0x00);
        if (txChan) {
            i2s_channel_disable(txChan);
            i2s_del_channel(txChan);
            txChan = nullptr;
        }
        digitalWrite(PIN_AUDIO_PWR, HIGH); // Cut codec rail for zero idle drain!
        i2sOn = false;
        batchHead = batchTail = 0;
        return true;
    }

private:
    static constexpr int BATCH_LEN = 64;
    uint32_t batch[BATCH_LEN];
    int batchHead = 0, batchTail = 0;
    bool i2sOn = false;
    i2s_chan_handle_t txChan = nullptr;
    bool paused = false;
    bool paEnabled = false;
    uint8_t volReg = 0xA8;

    bool writeReg(uint8_t reg, uint8_t val) {
        Wire.beginTransmission(ES8311_ADDR);
        Wire.write(reg);
        Wire.write(val);
        return (Wire.endTransmission() == 0);
    }

    bool initES8311() {
        // Probe ES8311 over shared I2C bus (SDA=47, SCL=48)
        Wire.beginTransmission(ES8311_ADDR);
        if (Wire.endTransmission() != 0) {
            Serial.println("[ES8311] Not found at 0x18");
            return false;
        }
        // Standard ES8311 DAC playback setup (slave mode, MCLK = 256 * Fs, 16-bit I2S)
        writeReg(0x45, 0x00);
        writeReg(0x01, 0x30);
        writeReg(0x02, 0x00); // pre_div=1, pre_multi=1
        writeReg(0x03, 0x10); // fs_mode=0, adc_osr=0x10
        writeReg(0x04, 0x10); // dac_osr=0x10 (256x MCLK)
        writeReg(0x05, 0x00); // adc/dac div=1
        writeReg(0x06, 0x03); // bclk div
        writeReg(0x07, 0x00);
        writeReg(0x08, 0xFF);
        writeReg(0x00, 0x80); // Power on chip (slave mode)
        delay(10);
        writeReg(0x01, 0x3F); // Enable all clocks (MCLK from MCLK pin)
        writeReg(0x09, 0x0C); // SDP IN: 16-bit I2S standard
        writeReg(0x0A, 0x0C); // SDP OUT: 16-bit I2S standard
        writeReg(0x0D, 0x01); // System power up
        writeReg(0x0E, 0x02); // Enable analog PGA/ADC ref
        writeReg(0x12, 0x00); // Power up DAC
        writeReg(0x13, 0x10); // Enable output to HP/SPK driver
        writeReg(0x1C, 0x6A);
        writeReg(0x37, 0x08); // DAC EQ bypass, normal ramp
        writeReg(0x31, 0x00); // Unmute DAC
        writeReg(0x32, volReg);
        Serial.printf("[ES8311] Initialized OK (vol=0x%02x)\n", volReg);
        return true;
    }

    bool flushBatch() {
        int remaining = batchTail - batchHead;
        if (remaining <= 0) {
            batchHead = batchTail = 0;
            return true;
        }
        size_t written = 0;
        if (!txChan) return false;
        i2s_channel_write(txChan, &batch[batchHead], remaining * sizeof(uint32_t), &written, 20);
        batchHead += written / sizeof(uint32_t);
        if (batchHead >= batchTail) {
            batchHead = batchTail = 0;
            return true;
        }
        return false;
    }
};
