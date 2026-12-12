//
//  Himalia firmware -- ocarina version
//
//  SAMPLE OUT is a physical-modelling ocarina (see ocarina.h): a Helmholtz
//  vessel driven by an air jet, so pitch, tone and onset follow the breath
//  like the real instrument. Made for mono control: one gate, one pitch CV,
//  one velocity CV. The panel, section by section:
//
//  SAMPLE section = the player
//   - SAMPLE TUNE knob + CV ....... pitch: knob over the model's range (semitones), CV 1 V/oct
//                                   (melody mode: the key)
//   - TRIGGER in / button ......... gate: blow while held, every new gate is tongued;
//                                   a pitch change while the gate is held is slurred
//   - RATCHET knob ................ model: soprano, alto, bass, double, triple, consort, duet
//   - SAMPLE SELECT knob + CV ..... tone: sweet and pure ... airy and reedy (and how much wind)
//   - A/B button (sample side) .... console reverb off / on (SNES / GameCube / Wii, per model)
//   - BIT switch .................. melody mode: the ocarina plays its own tunes on the gate clock
//
//  NOISE section = the air
//   - CLOCK RATE knob ............. breath (dynamics): soft ... loud; harder is a little sharper
//   - CV IN RATE jack ............. breath / velocity CV 0 ... +10 V (soft ... full)
//   - SAMPLE/HOLD CV OUT (DAC0) ... WIND: a smooth random modulation (sample & hold with
//                                   slew), +-5 V. A new gust on every note, gliding over half
//                                   the playing tempo; slow drifting gusts when nothing plays.
//                                   The same wind blows inside: breath noise gusts (more at the
//                                   airy end of SAMPLE SELECT) and a touch of breath
//   - DIGITAL NOISE OUT (PA22) .... 5 ms trigger on every ocarina note (tongued or slurred)
//   - LED CLK ..................... on while the ocarina sounds
//   - ANALOG NOISE OUT, noise mix knob, CV IN NOISE FILTER, comparator: analog
//     hardware, untouched by the firmware
//   - DIGITAL NOISE TRIGGER IN .... PHRASE: ends the phrase (sparkle if it came home), the
//                                   next note starts a new one; melody mode: breath + the
//                                   tune starts again from step 1 (sync to your pattern)
//
//  SQUARES section = the accompaniment, always in the ocarina's key
//   - SQUARES MAIN TUNE knob ...... octave under the ocarina: -3, -2, -1, 0 (4 detents)
//   - SQUARES MAIN TUNE CV ........ transpose, 1 V/oct
//   - SPREAD knob + CV ............ change: left = tune locked, right = always new
//   - A/B button (squares side) ... scale: A = ocarina 5-note (1 b3 5 6), B = major
//   - playing yourself: the squares harmonize your notes (I, IV, V, vi, ii of the key
//     they hear) with a drone on the key; melody mode: melody, chords, drone
//
//  Adaptive playing (expr.h): from the gates and notes alone the ocarina
//  scoops into leaps, slides slurred leaps, flicks into some phrases, wobbles
//  on held notes and falls off long last notes, more so the slower and more
//  legato you play. The melody generator gets Zelda-style chords and key
//  changes (zharm.h), and a phrase that comes home gets a "secret" sparkle.
//
//  Other changes against the factory firmware:
//   - linker scripts use the full 1 MB flash of the ATSAMD51J20A
//   - unused libraries removed (Wire, SdFat, Adafruit_SPIFlash)
//   - sample tune jack: correct pin (PB06) is switched to analog mode
//
#define HIMALIA_FW_VERSION "0.10.0-ocarina-beta"

#include "wiring_private.h"
#include "Adafruit_ZeroTimer.h"

#include "samd51_adc.h"

static void seqStep(uint16_t change_adc, bool scaleB);

#define MAX(a,b) ((a) > (b) ? a : b)
#define MIN(a,b) ((a) < (b) ? a : b)
#define RANGE(min,v,max)	  MIN(MAX(v,min),max)
#define MAP_RANGE(v,a,b,mi,ma) RANGE(mi,map(v,a,b,mi,ma),ma)


#include "ocarina.h"      // the ocarina voice
#include "melody.h"       // its own tunes
#include "zharm.h"        // Zelda-style chords, key changes
#include "expr.h"         // adaptive playing: gestures from gate + note
Ocarina           oc;
Melody            mel;
ZHarm             zh;
OcExpr            ex;
volatile bool     ext_gate  = false;       // trigger in / button held (from the audio interrupt)
volatile uint32_t ext_edges = 0;           // trigger rising edges
volatile uint32_t phrase_edges = 0;        // PHRASE trigger in (digital noise trigger in)
volatile uint8_t  phrase_pin = 0;          // 0 = not seen yet, 1 = PB22, 2 = PA27
volatile bool     melody_mode = false;     // BIT switch
static float      mel_semis = 0.0f;        // melody note above the key (melody mode)
static float      mel_harm  = -7.0f;       // duet harmony interval
static float      oc_key    = 69.0f;       // SAMPLE TUNE note (the key in melody mode)
/*

PA22 RandomOut    PWM Out ?
PA02 SQROut       DAC0
PA05 SampleOut    DAC1

PA19 SQ1 OUT  PA18 FilterCap1
PA12 SQ2 OUT  PA17 FilterCap2
PB15 SQ3 OUT  PA16 FilterCap3
PB14 SQ4 OUT  PA15 FilterCap4
PB13 SQ5 OUT  PA14 FilterCap5
PB12 SQ6 OUT  PA13 FilterCap6

PB08 SQR Tune ADC
PB09 SQR Spread ADC
PB07 Ratchet ADC
PB03 ClockSpeed ADC
PB06 Sample TUNE ADC
PB05 Sample Change ADC 

PA20 Taster A/B 
PA21 Taster LPF 
PB17 Taster BIT 
PB16 Taster Trigger

PB01 TriggerInput SamplePlay
PB02 TriggerInput Clk IN
PB04 Clk Input gesteckt 

PB00 LED CLK 
PB31 LED SampleChange 

PA23 LED SMD Inline (BootLoader)

*/



 // need to Test .... TODO: call this from setup function and uncomment return in Line 164
 void fixBOD33(){
    // A magic number in the unused area of the user page indicates that
    // the device is already updated with the current configuration.
    static const uint32_t magic = 0xa5f12945;
    const uint32_t *page        = (uint32_t *)NVMCTRL_USER;
    if (page[8] == magic)
      return;

    union {
      uint32_t data[128];
      uint8_t bytes[512];
    };

    // void V2Memory::Flash::UserPage::read(uint32_t data[128]) {
    memcpy(data, (const void *)NVMCTRL_USER, 512);

    Serial.println("current FUSES");
    Serial.println( data[0],HEX);
    Serial.println( data[1],HEX);
    Serial.println( data[2],HEX);
    Serial.println( data[3],HEX);
    Serial.println( data[4],HEX);
    Serial.println( data[5],HEX);
    Serial.println( data[6],HEX);
    Serial.println( data[7],HEX);
    Serial.println( data[8],HEX);



    // Ignore all current values; fix the fallout caused by the broken uf2
    // bootloader, which has erased the devices's factory calibration. Try to
    // restore it with known values
    //
    // User Page Dump (Intel Hex) of pristine SAMD51G19A:
    // :0200000400807A
    // :1040000039929AFE80FFECAEFFFFFFFFFFFFFFFF3C
    // :1040100010408000FFFFFFFFFFFFFFFFFFFFFFFFDC
    if (data[4] == 0xffffffff) {
      memset(bytes, 0xff, 512);
      data[0] = 0xfe9a9239; // 0xF69A9239
      data[1] = 0xaeecff80;
      data[4] = 0x00804010;
    }


    // Protect the bootloader area.
    data[0] = (data[0] & ~NVMCTRL_FUSES_BOOTPROT_Msk) | NVMCTRL_FUSES_BOOTPROT(13);

    // Enable the Brown-Out Detector
    data[0] &= ~FUSES_BOD33_DIS_Msk;

    // Set EEPROM size (4 Kb)
    data[1] = (data[1] & ~NVMCTRL_FUSES_SEESBLK_Msk) | NVMCTRL_FUSES_SEESBLK(1);
    data[1] = (data[1] & ~NVMCTRL_FUSES_SEEPSZ_Msk) | NVMCTRL_FUSES_SEEPSZ(3);

    // Add our magic, it will skip this configuration at startup.
    data[8] = magic;

    Serial.println("New FUSES");
    Serial.println( data[0],HEX);
    Serial.println( data[1],HEX);
    Serial.println( data[2],HEX);
    Serial.println( data[3],HEX);
    Serial.println( data[4],HEX);
    Serial.println( data[5],HEX);
    Serial.println( data[6],HEX);
    Serial.println( data[7],HEX);
    Serial.println( data[8],HEX);
   
    
    // uncomment to Write Fuses
    // return;


    // V2Memory::Flash::UserPage::write(data);
    while (NVMCTRL->STATUS.bit.READY == 0)
      ;

    // Manual write
    NVMCTRL->CTRLA.bit.WMODE = NVMCTRL_CTRLA_WMODE_MAN;

    // Erase page
    NVMCTRL->ADDR.reg  = (uint32_t)NVMCTRL_USER;
    NVMCTRL->CTRLB.reg = NVMCTRL_CTRLB_CMDEX_KEY | NVMCTRL_CTRLB_CMD_EP;
    while (NVMCTRL->STATUS.bit.READY == 0)
      ;

    // Page buffer clear
    NVMCTRL->ADDR.reg  = (uint32_t)NVMCTRL_USER;
    NVMCTRL->CTRLB.reg = NVMCTRL_CTRLB_CMDEX_KEY | NVMCTRL_CTRLB_CMD_PBC;
    while (NVMCTRL->STATUS.bit.READY == 0)
      ;

    // Write page
    uint32_t *addr = (uint32_t *)NVMCTRL_USER;
    for (uint8_t i = 0; i < 128; i += 4) {
      addr[i + 0] = data[i + 0];
      addr[i + 1] = data[i + 1];
      addr[i + 2] = data[i + 2];
      addr[i + 3] = data[i + 3];

      // Write quad word (128 bits)
      NVMCTRL->ADDR.reg  = (uint32_t)(addr + i);
      NVMCTRL->CTRLB.reg = NVMCTRL_CTRLB_CMDEX_KEY | NVMCTRL_CTRLB_CMD_WQW;
      while (NVMCTRL->STATUS.bit.READY == 0)
        ;
    }
    // Reboot to enable the new settings.
    delay(100);
    NVIC_SystemReset();

  }


Adafruit_ZeroTimer zt4 = Adafruit_ZeroTimer(4);

void TC4_Handler(){
  Adafruit_ZeroTimer::timerHandler(4);
}

/*
Adafruit_FlashTransport_QSPI flashTransport(PIN_QSPI_SCK, PIN_QSPI_CS, PIN_QSPI_IO0, PIN_QSPI_IO1, PIN_QSPI_IO2, PIN_QSPI_IO3);
Adafruit_SPIFlash flash(&flashTransport);

void dump_sector(uint32_t sector) {
  uint8_t buf[512];
  flash.readBuffer(sector*512, buf, 512);
  for(uint32_t row=0; row<32; row++)  {
    if ( row == 0 ) Serial.print("0");
    if ( row < 16 ) Serial.print("0");
    Serial.print(row*16, HEX);
    Serial.print(" : ");
    for(uint32_t col=0; col<16; col++)    {
      uint8_t val = buf[row*16 + col];
      if ( val < 16 ) Serial.print("0");
      Serial.print(val, HEX);
      Serial.print(" ");
    }
    Serial.println();
  }
}
*/




SAMD51_ADC adc51;
// Audio interrupt: 48MHz GCLK1 / TC_CLOCK_PRESCALER_DIV8 / (PER 125 + 1)
// = 47619 Hz. The 8 bit counter counts 0 ... 125, so one period is 126 ticks.
const float samplerate = 48000000.0 / 8.0 / 126.0;
const float reciprocal_sr = 1.0 / samplerate;





void setup() {
  //put your setup code here, to run once:

  fixBOD33();
  // First try remove DC from Ouputs
  dacInit();
  DAC->DATA[0].reg = 2048;   // ca 1.5V
  DAC->DATA[1].reg = 2048;
  while (DAC->SYNCBUSY.bit.DATA0);

  Serial.begin(115200);
  // while ( !Serial ) delay(10);   // wait for native usb
  Serial.println("Himalia ocarina firmware " HIMALIA_FW_VERSION);

  pinMode(PA13,INPUT); digitalWrite(PA13,false);
  pinMode(PA14,INPUT); digitalWrite(PA14,false);
  pinMode(PA15,INPUT); digitalWrite(PA15,false);
  pinMode(PA16,INPUT); digitalWrite(PA16,false);
  pinMode(PA17,INPUT); digitalWrite(PA17,false);
  pinMode(PA18,INPUT); digitalWrite(PA18,false);


  adc51.createADCMap();

  pinMode(PA23,OUTPUT); // LED
  pinMode(PB00,OUTPUT); // LED
  pinMode(PB31,OUTPUT); // LED

  pinMode(PA19,OUTPUT); // SQR1
  pinMode(PA12,OUTPUT); // SQR2
  pinMode(PB15,OUTPUT); // SQR1
  pinMode(PB14,OUTPUT); // SQR1
  pinMode(PB13,OUTPUT); // SQR1
  pinMode(PB12,OUTPUT); // SQR1

  pinMode(PA22,OUTPUT); // PWM OUT

  pinMode(PB01,INPUT_PULLUP); // SQR1
  pinMode(PA21,INPUT_PULLUP); // SQR1
  pinMode(PB17,INPUT_PULLUP); // 8Bit or sample Button
  pinMode(PB16,INPUT_PULLUP); // Manual Trigger
  pinMode(PB23,INPUT_PULLUP); // Manual Trigger
  // DIGITAL NOISE TRIGGER IN: one of these two (see renderAudio). The variant
  // has no Arduino names for PB22 / PA27: input with pull-up via the registers
  PORT->Group[PORTB].DIRCLR.reg = 1ul << 22;
  PORT->Group[PORTB].OUTSET.reg = 1ul << 22;
  PORT->Group[PORTB].PINCFG[22].reg = PORT_PINCFG_INEN | PORT_PINCFG_PULLEN;
  PORT->Group[PORTA].DIRCLR.reg = 1ul << 27;
  PORT->Group[PORTA].OUTSET.reg = 1ul << 27;
  PORT->Group[PORTA].PINCFG[27].reg = PORT_PINCFG_INEN | PORT_PINCFG_PULLEN;

  ocInit(oc);
  ocControl(oc);
  exprInit(ex);
  zhInit(zh);
  melInit(mel);
  seqStep(0, false);   // start the squares with a defined pattern
  melInit(mel);        // ... and the tune from its first step

#ifndef HIMALIA_NO_CMCC
  // Instruction cache (CMCC). The audio interrupt runs from flash; without the
  // cache every fetch waits for the flash wait states. Invalidate, then enable.
  CMCC->MAINT0.bit.INVALL = 1;
  CMCC->CTRL.bit.CEN = 1;
#endif

#ifdef HIMALIA_DAC_EVENT_CLOCK
  // Hardware sample clock (EXPERIMENTAL, not yet tested on a board): TC4 match
  // 0 is routed through the event system to the DAC start inputs, so both DAC
  // channels convert exactly on the timer. The ISR then only computes the next
  // sample, which removes the interrupt latency from the output (a fixed
  // one-sample delay instead).
  MCLK->APBBMASK.reg |= MCLK_APBBMASK_EVSYS;
  TC4->COUNT8.EVCTRL.reg = TC_EVCTRL_MCEO0;                   // match 0 -> event out
  EVSYS->USER.reg = EVSYS_USER_CHANNEL(1) | EVSYS_USER_USER(EVSYS_ID_USER_DAC_START_0);
  EVSYS->Channel[0].CHANNEL.reg = EVSYS_CHANNEL_EVGEN(EVSYS_ID_GEN_TC4_MCX_0) |
                                  EVSYS_CHANNEL_PATH_SYNCHRONOUS;
  EVSYS->USER.reg = EVSYS_USER_CHANNEL(1) | EVSYS_USER_USER(EVSYS_ID_USER_DAC_START_1);
  DAC->EVCTRL.reg = DAC_EVCTRL_STARTEI0 | DAC_EVCTRL_STARTEI1;
#endif

  // create Time for AudioSamples
  zt4.configure(TC_CLOCK_PRESCALER_DIV8, // prescaler
                TC_COUNTER_SIZE_8BIT,   // bit width of timer/counter
                TC_WAVE_GENERATION_MATCH_PWM  // match style
                );

  zt4.setPeriodMatch(125, 250, 0); // 1 match, channel 0
  zt4.setCallback(true, TC_CALLBACK_CC_CHANNEL0, renderAudio);  // set DAC in the callback
  zt4.enable(true);

  adc51.beginSyncInput(PB01, ADC_Channel13);   // CV IN RATE = breath CV, sampled in the audio interrupt
}

//
//  NoiseGenerator
//
class LFSR {
  private:
  uint16_t reg;
  public:
  LFSR(uint16_t seed) : reg(seed) {}
  uint16_t next() {
    uint8_t b = ((reg >> 0) ^ (reg >> 1) ^ (reg >> 3) ^ (reg >> 12)) & 1;
    reg = (reg >> 1) | (b << 15);
    return reg;
  }
};
LFSR lsfr1(0xA1e);


//
//  AUDIO RENDERER Parms
//
volatile float thea[6]     = { 0.0  , 0.0    , 0.0    , 0.0    , 0.0    , 0.0   };
volatile float thea_inc[6] = { 0.001, 0.00101, 0.00102, 0.00105, 0.00107, 0.00109};
volatile float sq_TRS[6]   = { 0.0  ,0.0     ,0.0     ,0.0     ,0.0     ,0.0};
volatile float flt_TRS[6]   = { 0.0  ,0.0     ,0.0     ,0.0     ,0.0     ,0.0};
volatile float spreads[6]  = { 0.0001f, 0.0001002f, 0.0001003f,0.0001007f,0.0001011f,0.0001017f};

//
//  Breath CV (CV IN RATE jack), sampled every audio tick on ADC0:
//  0 ... +10 V = soft ... full breath. Unpatched = full (the knob alone).
//
#define SYNC_ZERO        2028      // ADC value at 0 V (same input stage as the other CV ins)
#define SYNC_UNPATCHED   4000      // normalled jack reads above this (~ +9.4 V)
#define BREATH_CV_FULL   (209.0f * 9.4f)   // ADC steps from 0 V to full breath

volatile uint32_t audio_tick = 0;          // counts 48 kHz audio ticks

//
//  Generative sequencer state
//
volatile uint32_t seq_steps_pending = 0;   // set by the audio interrupt on each trigger
// Wind modulation on the analog noise out (DAC0), +-5 V.
// Output stage (schematic): Vout = DAC volts x 3.397 - 6.05 V
//   -> 0 V at DAC code ~2210, ~365 codes per volt. Fine tune here if needed.
#define SEQ_CV_ZERO_CODE   2210.0f
#define SEQ_CV_CODES_PER_V  365.3f
volatile float    wind_target = 0.0f;      // sample & hold value (-1 ... 1)
volatile float    wind_coef   = 0.0001f;   // slew per audio tick
static uint32_t   wind_last_ms = 0;
volatile uint32_t seq_trig_ticks = 0;      // > 0: trigger out (PA22) is high
#define SEQ_TRIG_TICKS  238                // 5 ms
static float      ext_note = 0.0f;         // last played note (external mode)
static uint16_t   seq_reg   = 0xB3A5;      // 16 bit texture register (which squares sound)
static uint32_t   seq_rng   = 0x12345678;  // xorshift random
static uint32_t   seq_pos   = 0;

static uint32_t seqRand() {
  seq_rng ^= seq_rng << 13; seq_rng ^= seq_rng >> 17; seq_rng ^= seq_rng << 5;
  return seq_rng;
}

static inline float semisToRatio(int32_t semis) {
  return exp2f((float)semis * (1.0f / 12.0f));
}

// adaptive playing -> the ocarina's gesture parameters
static void ocApplyNote(const ExprNote &e) {
  oc.x_scoop      = e.scoop_cents;
  oc.x_scoop_rate = e.scoop_ms > 0.0f ? 3.0f / (e.scoop_ms * 0.001f * OC_SR) : 0.01f;
  oc.x_grace      = e.grace_cents;
  oc.x_grace_n    = (uint32_t)(e.grace_ms * 0.001f * OC_SR);
  oc.x_wobble     = e.wobble_cents;
  oc.x_fall       = 0.0f;
  oc.x_rel        = 1.0f / (0.020f * OC_SR);
}
static void ocApplyFall(const ExprFall &f) {
  if (f.ms > 0.0f) {
    oc.x_fall      = f.cents;
    oc.x_fall_rate = 2.0f / (f.ms * 0.001f * OC_SR);
    oc.x_rel       = 2.5f / (f.ms * 0.001f * OC_SR);     // breath fades with the fall
  } else {
    oc.x_fall      = 0.0f;
    oc.x_fall_rate = 0.01f;
    oc.x_rel       = 1.0f / (0.020f * OC_SR);
  }
}
// the "secret" sparkle: rising broken tonic chord, two octaves, high up
static void ocSparkle(float key_midi, bool minor) {
  float base = key_midi;
  while (base < 84.0f) base += 12.0f;
  while (base >= 96.0f) base -= 12.0f;
  static const int8_t maj[OC_SPARK_N] = { 0, 4, 7, 12, 16, 19, 24 };
  static const int8_t mnr[OC_SPARK_N] = { 0, 3, 7, 12, 15, 19, 24 };
  for (int i = 0; i < OC_SPARK_N; i++) oc.sp.hz[i] = ocHz(base + (minor ? mnr[i] : maj[i]));
  oc.sp.req++;
}

// a new gust: sample & hold a random value, slew over half the playing tempo
static void windNote(uint32_t now) {
  wind_target = (float)(seqRand() & 0xFFFF) * (2.0f / 65536.0f) - 1.0f;
  float pace = ex.pace;
  if(pace < 0.05f) pace = 0.05f;
  if(pace > 2.0f)  pace = 2.0f;
  wind_coef = 1.0f / (0.5f * pace * OC_SR);
  wind_last_ms = now;
}
// nothing playing: slow drifting gusts
static void windIdle(uint32_t now) {
  if(now - wind_last_ms > 1500u){
    wind_target = (float)(seqRand() & 0xFFFF) * (2.0f / 65536.0f) - 1.0f;
    wind_coef = 1.0f / (0.8f * OC_SR);
    wind_last_ms = now;
  }
}

// squares when you play yourself: harmonize the note in the key they hear
static void extSquares(uint16_t r) {
  const float relf = ext_note - (72.0f + (float)ex.key);          // above the key
  int rel = (int)floorf(relf + 0.5f);
  const ZChord ch = zhHarmonize(zhMod12(rel));
  spreads[0] = exp2f(relf * (1.0f / 12.0f));                       // your note
  spreads[1] = semisToRatio(zhChordTone(ch, 0) - 12);              // chord root (bass)
  spreads[2] = semisToRatio(zhChordTone(ch, 1));                   // chord third
  spreads[3] = semisToRatio(zhChordTone(ch, 2));                   // chord fifth
  spreads[4] = exp2f(relf * (1.0f / 12.0f) + 1.0f);                // your note, octave up
  spreads[5] = semisToRatio(-12);                                  // drone on the key
  const bool on[6] = { true, (r & 0x0100) != 0, (r & 0x0200) != 0, (r & 0x0400) != 0,
                       (r & 0x0800) != 0 && (r & 0x0020) != 0, true };
  for(int i = 0; i < 6; i++){
    const float pw = (float)((r >> (i * 2)) & 3) * 0.2f;
    sq_TRS[i]  = on[i] ? pw : 3.0f;
    flt_TRS[i] = ((r >> (i + 6)) & 1) ? -3.0f : 3.0f;
  }
}

// one melody step (clock): the generator, the chords, the squares and, in
// melody mode, the ocarina
static void seqStep(uint16_t change_adc, bool scaleB) {
  // change: 0 (locked) ... 1 (always new)
  float p = (float)((int32_t)change_adc - 250) * (1.0f / (3700.0f - 250.0f));
  if(p < 0.05f) p = 0.0f;                         // small dead zone: really locked
  if(p > 1.0f)  p = 1.0f;

  if(!melody_mode){                               // playing yourself: harmonize
    uint16_t bit = seq_reg >> 15;
    if((float)(seqRand() & 0xFFFF) < p * 0.5f * 65536.0f) bit ^= 1;
    seq_reg = (uint16_t)((seq_reg << 1) | bit);
    extSquares(seq_reg);
    return;
  }

  const int32_t n = scaleB ? 7 : 4;
  const int pos = mel.pos;                        // 0 ... 31 inside the tune
  if(pos == 0){
    zhTuneStart(zh, p);                           // progression, key change
    if(zh.came_home || (p == 0.0f && (zh.tunes % 8) == 0))
      ocSparkle(oc_key + (float)zh.key_off, !scaleB);
  }
  const MelStep s = melStep(mel, p, n);
  const ZChord &ch = zhChord(zh, pos, scaleB);

  // texture register: shifts every step, flips with the same change amount
  uint16_t bit = seq_reg >> 15;
  if((float)(seqRand() & 0xFFFF) < p * 0.5f * 65536.0f) bit ^= 1;
  seq_reg = (uint16_t)((seq_reg << 1) | bit);
  seq_pos++;

  if(s.type == MEL_HOLD) return;                  // the note goes on

  if(s.type == MEL_REST){
    for(int i = 0; i < 5; i++) sq_TRS[i] = 3.0f;  // breath: only the drone stays
    if(melody_mode && oc.gate){
      ocApplyFall(exprNoteOff(ex, millis()));
      oc.gate = false;
    }
    return;
  }

  const int32_t k = zh.key_off;
  const int32_t rel = zhMelSemis(s.degree, ch, scaleB, (pos & 3) == 0);         // above the key
  const int32_t semis = k + rel;
  const uint16_t r = seq_reg;

  // voice ratios relative to the MAIN TUNE pitch: melody, chord, drone
  spreads[0] = semisToRatio(semis);                              // melody
  spreads[1] = semisToRatio(k + zhChordTone(ch, 0) - 12);        // chord root (bass)
  spreads[2] = semisToRatio(k + zhChordTone(ch, 1));             // chord third
  spreads[3] = semisToRatio(k + zhChordTone(ch, 2));             // chord fifth
  spreads[4] = semisToRatio(semis + 12);                         // melody octave up
  spreads[5] = semisToRatio(k - 12);                             // drone on the key

  seq_trig_ticks = SEQ_TRIG_TICKS;                // trigger out on every melody note
  windNote(millis());                             // a new gust

  // which squares sound (melody always; others from the texture register)
  const bool on[6] = { true, (r & 0x0100) != 0, (r & 0x0200) != 0, (r & 0x0400) != 0,
                       (r & 0x0800) != 0 && (r & 0x0020) != 0, true };
  for(int i = 0; i < 6; i++){
    const float pw = (float)((r >> (i * 2)) & 3) * 0.2f;      // 0, 0.2, 0.4, 0.6
    sq_TRS[i]  = on[i] ? pw : 3.0f;                             // 3 = voice silent
    flt_TRS[i] = ((r >> (i + 6)) & 1) ? -3.0f : 3.0f;           // filter cap per voice on / off
  }

  // the ocarina plays the tune; duet: the chord tone below
  mel_semis = (float)semis;
  mel_harm  = (float)(zhChordToneBelow(ch, rel) - rel);
  if(melody_mode){
    const float note = oc_key + mel_semis;
    const ExprNote e = exprNoteOn(ex, millis(), note, s.slur && oc.gate);
    ocApplyNote(e);
    oc.midi = note;
    oc.harm = mel_harm;
    ocControl(oc);
    if(s.slur && oc.gate){                        // slurred from the last note
      if(e.scoop_cents != 0.0f) oc.slide++;
    } else {
      oc.tongue++;                                // tongued
    }
    oc.gate = true;
  }
}

//
//  Selector knob with hysteresis. Same mapping as MAP_RANGE(v,lo,hi,0,maxStep)
//  but it only switches when the knob is clearly inside the next step.
//
static uint16_t selectHyst(int32_t v, int32_t lo, int32_t hi, int32_t maxStep, uint16_t &state) {
  const int32_t H = 4;                                   // 4/16 = 1/4 step hysteresis
  int32_t x16 = (v - lo) * maxStep * 16 / (hi - lo);     // position in 1/16 steps
  int32_t lower = (int32_t)state * 16 - H;
  int32_t upper = (int32_t)state * 16 + 16 + H;
  if(x16 < lower || x16 >= upper){
    int32_t n = x16 / 16;
    if(x16 < 0) n = 0;
    if(n > maxStep) n = maxStep;
    state = (uint16_t)n;
  }
  return state;
}

//
//  AUDIO RENDERER callback for a single sample
//
void renderAudio() {

  ++audio_tick;

  // ---- breath CV: CV IN RATE sampled every tick
  {
    static float cvm = 1.0f;
    static float target = 1.0f;
    if(adc51.syncRunning && ADC0->INTFLAG.bit.RESRDY){
      const int32_t v = ADC0->RESULT.reg;
      ADC0->SWTRIG.bit.START = 1;                            // next sample
      if(v < SYNC_UNPATCHED){
        float f = (float)(v - SYNC_ZERO) * (1.0f / BREATH_CV_FULL);
        if(f < 0.0f) f = 0.0f;
        if(f > 1.0f) f = 1.0f;
        target = 0.6f + 0.4f * f;                            // 0 V = soft, never silent
      } else {
        target = 1.0f;                                       // unpatched: the knob alone
      }
    }
    cvm += (target - cvm) * 0.004f;                          // ~5 ms, no zipper
    oc.cv_mul = cvm;
  }

  // SuperSQUARE Ramps generate binary pattern
  bool sqr_pins[6];
  bool flt_pins[6];
  for(int i = 0 ; i < 6 ; i++){
    thea[i]+=thea_inc[i];
    if(thea[i]>1.0f) thea[i]-=2.0f;
    sqr_pins[i] = (thea[i]>sq_TRS[i]);
    flt_pins[i] = (thea[i]>flt_TRS[i]);
  }
  // Pin assign signals as fast as possible for generated binary pattern
  if(sqr_pins[0])  PORT->Group[PORTA].OUTCLR.reg = 1ul << 19; else   PORT->Group[PORTA].OUTSET.reg = 1ul << 19;
  if(sqr_pins[1])  PORT->Group[PORTA].OUTCLR.reg = 1ul << 12; else   PORT->Group[PORTA].OUTSET.reg = 1ul << 12;
  if(sqr_pins[2])  PORT->Group[PORTB].OUTCLR.reg = 1ul << 15; else   PORT->Group[PORTB].OUTSET.reg = 1ul << 15;
  if(sqr_pins[3])  PORT->Group[PORTB].OUTCLR.reg = 1ul << 14; else   PORT->Group[PORTB].OUTSET.reg = 1ul << 14;
  if(sqr_pins[4])  PORT->Group[PORTB].OUTCLR.reg = 1ul << 13; else   PORT->Group[PORTB].OUTSET.reg = 1ul << 13;
  if(sqr_pins[5])  PORT->Group[PORTB].OUTCLR.reg = 1ul << 12; else   PORT->Group[PORTB].OUTSET.reg = 1ul << 12;

  if(flt_pins[0])  PORT->Group[PORTA].DIRSET.reg = 1ul << 13; else   PORT->Group[PORTA].DIRCLR.reg = 1ul << 13;
  if(flt_pins[1])  PORT->Group[PORTA].DIRSET.reg = 1ul << 14; else   PORT->Group[PORTA].DIRCLR.reg = 1ul << 14;
  if(flt_pins[2])  PORT->Group[PORTA].DIRSET.reg = 1ul << 15; else   PORT->Group[PORTA].DIRCLR.reg = 1ul << 15;
  if(flt_pins[3])  PORT->Group[PORTA].DIRSET.reg = 1ul << 16; else   PORT->Group[PORTA].DIRCLR.reg = 1ul << 16;
  if(flt_pins[4])  PORT->Group[PORTA].DIRSET.reg = 1ul << 17; else   PORT->Group[PORTA].DIRCLR.reg = 1ul << 17;
  if(flt_pins[5])  PORT->Group[PORTA].DIRSET.reg = 1ul << 18; else   PORT->Group[PORTA].DIRCLR.reg = 1ul << 18;



  // Forward Button + Trigger to LED
  static bool     previous_trigger = false;
  if (  (PORT->Group[PORTB].IN.reg & (1ul << 16))  &&      // Trigger from Button
        (PORT->Group[PORTB].IN.reg & (1ul << 23))     ) {  // Trigger from jack
    PORT->Group[PORTB].OUTCLR.reg = 1ul << 31;             // trigger fire!
    previous_trigger=false;
  } else {
    PORT->Group[PORTB].OUTSET.reg = 1ul << 31;
    if(!previous_trigger){          // check for edge
      ext_edges++;                    // a new note (handled in loop: interpretation first)
      seq_steps_pending++;            // clock the melody / squares
    }
    previous_trigger=true;
  }
  ext_gate = previous_trigger;        // blow while the gate is held

  // PHRASE trigger: the DIGITAL NOISE TRIGGER IN jack. The factory firmware
  // never read it, so its pin is not documented; it is one of the two free
  // digital inputs next to the sample trigger (PB22 / PA27). Both are
  // watched: the idle level is learned in the first 100 ms, a change that
  // lasts 1 ms is a trigger, and a pin that toggles by itself (more than 30
  // times in a second) is switched off.
  {
    static uint32_t t = 0;
    static bool     idle[2], dead[2] = { false, false };
    static uint16_t cnt[2] = { 0, 0 };
    static uint32_t since[2] = { 0, 0 }, burst[2] = { 0, 0 }, burst_t[2] = { 0, 0 };
    const bool lv[2] = { (PORT->Group[PORTB].IN.reg & (1ul << 22)) != 0,
                         (PORT->Group[PORTA].IN.reg & (1ul << 27)) != 0 };
    if(t < 4762){ idle[0] = lv[0]; idle[1] = lv[1]; t++; }
    else for(int k = 0; k < 2; k++){
      if(dead[k]) continue;
      since[k]++;
      if(lv[k] != idle[k]){ if(cnt[k] < 60000) cnt[k]++; } else cnt[k] = 0;
      if(cnt[k] == 48 && since[k] > 2380){              // 1 ms on, 50 ms after the last one
        since[k] = 0;
        phrase_edges++;
        phrase_pin = (uint8_t)(k + 1);
        if(audio_tick - burst_t[k] > 47619){ burst_t[k] = audio_tick; burst[k] = 0; }
        if(++burst[k] > 30) dead[k] = true;
      }
    }
  }

  {
    float out = ocTick(oc);

    int32_t dl = 2048 + (int32_t)(out * 2047.0f);
    if(dl < 0) dl = 0;  if(dl > 4095) dl = 4095;
    DAC->DATA[1].reg = (uint16_t)dl;            // SAMPLE OUT
    // analog noise out: the wind (slewed sample & hold), +-5 V; it also blows inside
    static float wind = 0.0f;
    wind += (wind_target - wind) * wind_coef;
    oc.wind = wind;
    DAC->DATA[0].reg = (uint16_t)(SEQ_CV_ZERO_CODE + wind * (5.0f * SEQ_CV_CODES_PER_V));

    // melody trigger out (PA22, former digital noise out): 5 ms per note
    if(seq_trig_ticks){
      seq_trig_ticks--;
      PORT->Group[PORTA].OUTSET.reg = 1ul << 22;
    } else {
      PORT->Group[PORTA].OUTCLR.reg = 1ul << 22;
    }

    // LED CLK: on while the ocarina sounds
    if(ocLevel(oc) > 0.05f) PORT->Group[PORTB].OUTSET.reg = 1ul << 0;
    else                    PORT->Group[PORTB].OUTCLR.reg = 1ul << 0;
  }
}





//
//  Bipolar CV inputs. The input stage (buffer + 20k / 6k8 to 3V3 / 10k to GND)
//  maps about -10 V ... +10 V onto the ADC, with 0 V near the middle.
//  The values below come from the resistor values in the schematic; measure
//  your module with the serial monitor (115200 baud, see below) to fine tune.
//
#define CV_ZERO_ADC        2028.0f   // ADC reading at 0 V
#define CV_COUNTS_PER_VOLT  208.9f   // ADC steps per volt
#define CV_UNPATCHED        4090     // reading of an unpatched (normalled) jack

static inline float cvVolts(uint16_t adc) {
  return ((float)adc - CV_ZERO_ADC) * (1.0f / CV_COUNTS_PER_VOLT);
}

// the knob's range for each model (MIDI notes)
static void ocKnobRange(int model, float &lo, float &hi) {
  switch(model){
    case OC_SOPRANO: lo = OC_R_SOP.lo;  hi = OC_R_SOP.hi;  break;
    case OC_BASS:    lo = OC_R_BASS.lo; hi = OC_R_BASS.hi; break;
    case OC_DOUBLE:  lo = OC_R_CH1.lo;  hi = OC_R_CH2.hi;  break;
    case OC_TRIPLE:  lo = OC_R_CH1.lo;  hi = OC_R_CH3.hi;  break;
    default:         lo = OC_R_ALTO.lo; hi = OC_R_ALTO.hi; break;
  }
}

// ---- gamify: secrets found give hearts. Every 5 secrets adds a heart container
// (3 at the start, 12 at most). A model change blinks the hearts on PA23.
static uint16_t secrets = 0;
static uint8_t  blink_left = 0;
static uint32_t blink_next = 0;
static void secretFound(float key_midi, bool minor) {   // a phrase came home: a secret
  if(secrets < 60000) secrets++;
  ocSparkle(key_midi, minor);
}
static uint8_t heartCount() {
  uint16_t h = 3 + secrets / 5;
  return (uint8_t)(h > 12 ? 12 : h);
}
static void heartBlink() {                               // called from loop(), not from the ISR
  if(!blink_left) return;
  if((int32_t)(millis() - blink_next) < 0) return;
  blink_next = millis() + 120;
  blink_left--;
  digitalWrite(PA23, (blink_left & 1) ? HIGH : LOW);     // last step leaves it off
}

// ---- echo challenge (Wind's Requiem style): after a phrase trigger the module
// sings a three-note motif; you copy its rhythm on the trigger. Good copy =
// a secret and a heart.
static uint8_t  echo = 0;                 // 0 idle, 1 sing, 2 listen
static uint32_t echo_t = 0;
static uint8_t  echo_i = 0, echo_nt = 0;
static uint32_t echo_taps[3];
static uint32_t echo_phrase_seen = 0;
static bool     game_on = false;         // off = a plain ocarina, nothing to copy
static uint32_t last_phrase_t = 0;       // double tap on PHRASE = game on / off
static const uint16_t ECHO_AT[3]  = { 0, 400, 800 };   // ms, the motif
static const float    ECHO_SEMI[3] = { 0.0f, 4.0f, 7.0f };   // major triad

void loop() {
  // "Fairy" chime on power-up: the start screen of every game
  static bool booted = false;
  if(!booted){ booted = true; ocSparkle(84.0f, false); }
  heartBlink();

  // CLOCK RATE knob = breath: soft ... loud (centre = in tune)
  uint16_t breath_poti = adc51.readAnalog(PB02,ADC_Channel14,false);
  {
    float k = (float)breath_poti * (1.0f / 4000.0f);
    if(k > 1.0f) k = 1.0f;
    static float k_smooth = 0.5f;
    k_smooth += (k - k_smooth) * 0.1f;
    oc.dyn = k_smooth;
  }

  // BIT switch: melody mode
  {
    const bool mm = !(PORT->Group[PORTB].IN.reg & (1ul << 17));
    if(mm != melody_mode){
      melody_mode = mm;
      oc.gate = false;
    }
  }

  // RATCHET knob -> model, with hysteresis
  uint16_t model_adc = adc51.readAnalog(PB07,ADC_Channel9,true);
  static uint16_t model_state = OC_ALTO;
  const int model = selectHyst(model_adc, 300, 3750, OC_MODELS - 1, model_state);
  if(model != oc.model){
    __disable_irq();
    oc.model = model;
    ocClear(oc);
    ocSparkle(84.0f + 2.0f * (float)model, (model & 1) != 0);   // "item get": each model its own fanfare
    if(game_on) blink_left = 2 * heartCount();                 // show the hearts (game mode)
    __enable_irq();
  }

  // -----------------------------------------------------------------
  // SAMPLE TUNE: knob over the model's range in semitones, CV 1 V/oct on top
  uint16_t sample_pitch_poti = adc51.readAnalog(PA07,ADC_Channel7,false);
  uint16_t sample_pitch_jack = adc51.readAnalog(PB06,ADC_Channel8,true);   // ADC1 AIN8 = PB06 (was PA06)
  {
    float lo, hi;
    ocKnobRange(model, lo, hi);
    // melody mode: the knob picks the key, low in the range so the tune has room
    if(melody_mode) hi = lo + 11.0f;
    static float knob_note = 72.0f;
    const float kn = lo + (float)sample_pitch_poti * ((hi - lo) / 4095.0f);
    if(kn > knob_note + 0.7f || kn < knob_note - 0.7f) knob_note = floorf(kn + 0.5f);   // semitones, hysteresis
    float note = knob_note;
    if(sample_pitch_jack < CV_UNPATCHED)                  // jack in use
      note += cvVolts(sample_pitch_jack) * 12.0f;         // 1 V/oct
    oc_key = note;
    const uint32_t now = millis();
    windIdle(now);
    if(melody_mode){
      oc.midi = note + mel_semis;
      oc.harm = mel_harm;
    } else {
      // external notes: read the gate + note stream like a player would
      static uint32_t edges_seen = 0;
      static bool     ext_on = false;
      const uint32_t ed = ext_edges;
      const bool     eg = ext_gate;
      if(ed != edges_seen){                               // new gate: tongued note
        edges_seen = ed;
        if(echo == 2 && echo_nt < 3) echo_taps[echo_nt++] = now;   // a copy-tap
        ocApplyNote(exprNoteOn(ex, now, note, false));
        ext_note = note;
        oc.midi = note;
        oc.harm = exprThirdBelow(ex, note) - note;        // duet: third below in the found key
        ocControl(oc);
        oc.gate = true;
        oc.tongue++;
        ext_on = true;
        seq_trig_ticks = SEQ_TRIG_TICKS;                  // trigger out
        windNote(now);
      } else if(ext_on && eg && (note > ext_note + 0.5f || note < ext_note - 0.5f)){
        const ExprNote e = exprNoteOn(ex, now, note, true);   // pitch change under the gate: slur
        ocApplyNote(e);
        ext_note = note;
        oc.midi = note;
        oc.harm = exprThirdBelow(ex, note) - note;
        ocControl(oc);
        if(e.scoop_cents != 0.0f) oc.slide++;
        seq_trig_ticks = SEQ_TRIG_TICKS;
        windNote(now);
        extSquares(seq_reg);                              // squares follow the slur
      } else {
        oc.midi = note;
      }
      if(ext_on && !eg){                                  // gate released
        ocApplyFall(exprNoteOff(ex, now));
        oc.gate = false;
        ext_on = false;
        sq_TRS[0] = 3.0f; sq_TRS[4] = 3.0f;               // squares: your note stops, chord stays
      }
      if(exprSparkle(ex, now))                            // phrase came home: sparkle
        secretFound(84.0f + (float)ex.key, false);

      // echo challenge: a phrase trigger starts it
      if(phrase_edges != echo_phrase_seen){
        echo_phrase_seen = phrase_edges;
        if(now - last_phrase_t < 600){                    // double tap: game on / off
          game_on = !game_on;
          last_phrase_t = 0;
          echo = 0;
          digitalWrite(PA23, game_on ? HIGH : LOW);
          blink_left = 0;
        } else {
          last_phrase_t = now;
          if(game_on && echo == 0){                       // single tap: sing the motif
            echo = 1; echo_t = now; echo_i = 0; echo_nt = 0;
          }
        }
      }
      if(echo == 1){                                      // the module sings
        while(echo_i < 3 && now - echo_t >= ECHO_AT[echo_i]){
          if(oc.gate){ ocApplyFall(exprNoteOff(ex, now)); oc.gate = false; }
          ocApplyNote(exprNoteOn(ex, now, note + ECHO_SEMI[echo_i], false));
          oc.midi = note + ECHO_SEMI[echo_i];
          ocControl(oc);
          oc.gate = true; oc.tongue++;
          echo_i++;
        }
        if(echo_i == 3 && now - echo_t >= 800 + 300){     // last note rings, then silence
          if(oc.gate){ ocApplyFall(exprNoteOff(ex, now)); oc.gate = false; }
          echo = 2; echo_t = now; echo_nt = 0;             // your turn
        }
      } else if(echo == 2){                               // you copy the rhythm
        bool done = (echo_nt == 3);
        if(done){
          const int32_t d1 = (int32_t)(echo_taps[1] - echo_taps[0]) - 400;
          const int32_t d2 = (int32_t)(echo_taps[2] - echo_taps[1]) - 400;
          if(d1 > -140 && d1 < 140 && d2 > -140 && d2 < 140)
            secretFound(84.0f + (float)ex.key, true);      // copied: a secret and a heart
          echo = 0;
        } else if(now - echo_t > 4000){                    // too slow: no point
          echo = 0;
        }
      }
    }


    // PHRASE trigger in: the phrase ends here, the next note starts a new one.
    // Melody mode: take a breath and start the tune from its first step
    // (sync the tune to your sequencer's bar / pattern).
    static uint32_t phrase_seen = 0;
    if(phrase_edges != phrase_seen){
      phrase_seen = phrase_edges;
      if(melody_mode){
        mel.pos = 0;
        if(oc.gate){ ocApplyFall(exprNoteOff(ex, now)); oc.gate = false; }
        for(int i = 0; i < 5; i++) sq_TRS[i] = 3.0f;
      }
      if(exprPhrase(ex, now))
        {
          const bool scaleB = !(PORT->Group[PORTA].IN.reg & (1ul << 21));
          secretFound(melody_mode ? oc_key + (float)zh.key_off : 84.0f + (float)ex.key, melody_mode && !scaleB);
        }
    }
  }

  // -----------------------------------------------------------------
  // SQUARES: always in the ocarina's key. MAIN TUNE knob = octave under the
  // ocarina (-3 ... 0, 4 detents), MAIN TUNE CV = transpose 1 V/oct
  uint16_t sqr_pitch_poti = adc51.readAnalog(PB03,ADC_Channel15,false);  // Manual_6XSqr_Pitch Poti
  uint16_t sqr_pitch_jack = adc51.readAnalog(PB04,ADC_Channel6,true);    // CV_6XSqr_Pitch Poti
  static uint16_t sq_oct_state = 1;
  const int sq_oct = selectHyst(sqr_pitch_poti, 300, 3750, 3, sq_oct_state);
  float sq_key = (melody_mode ? oc_key : 72.0f + (float)ex.key) - 36.0f + 12.0f * (float)sq_oct;
  if(sqr_pitch_jack < 4000) sq_key += cvVolts(sqr_pitch_jack) * 12.0f;
  // squares phase runs -1 ... +1, so one cycle = 2.0 of phase
  const float inc_sqr = 2.0f * ocHz(sq_key) * reciprocal_sr;
  thea_inc[0]=  spreads[0] * inc_sqr;
  thea_inc[1]=  spreads[1] * inc_sqr;
  thea_inc[2]=  spreads[2] * inc_sqr;
  thea_inc[3]=  spreads[3] * inc_sqr;
  thea_inc[4]=  spreads[4] * inc_sqr;
  thea_inc[5]=  spreads[5] * inc_sqr;

  // -----------------------------------------------------------------
  // SAMPLE SELECT knob + CV -> tone 0 ... 1 (lightly smoothed)
  uint16_t cv_sample_select_adc = adc51.readAnalog(PB09,ADC_Channel3,false);
  uint16_t prg8_smpl_select_adc = adc51.readAnalog(PA06,ADC_Channel6,false);
  float tb_target = (float)((int32_t)prg8_smpl_select_adc - 310) * (1.0f / (3750.0f - 310.0f));
  if(cv_sample_select_adc < 4000)                       // CV: -10 ... +10 V = whole range
    tb_target += cvVolts(cv_sample_select_adc) * 0.1f;
  if(tb_target < 0.0f) tb_target = 0.0f;
  if(tb_target > 1.0f) tb_target = 1.0f;
  static float tb_smooth = 0.3f;
  tb_smooth += (tb_target - tb_smooth) * 0.1f;
  oc.timbre = tb_smooth;

  // A/B button (sample side) -> temple reverb
  oc.reverb = !(PORT->Group[PORTA].IN.reg & (1ul << 20));   // PA20 button A/B

  // -----------------------------------------------------------------
  // melody steps (clock = SAMPLE TRIGGER in / button)
  //   SPREAD ....... change: left = tune locked, right = always new
  //   A/B button ... scale: A = ocarina 5-note, B = major
  while(seq_steps_pending){
    __disable_irq();
    seq_steps_pending--;
    __enable_irq();
    uint16_t spread_adc = adc51.readAnalog(PB05,ADC_Channel7,true);
    seqStep(spread_adc, !(PORT->Group[PORTA].IN.reg & (1ul << 21)));
  }

  ocControl(oc);

  // Serial monitor (115200 baud): raw CV readings, twice per second, for calibration
  static uint32_t dbg_ms = 0;
  if(Serial && millis() - dbg_ms > 500){
    dbg_ms = millis();
    Serial.print("tune_cv ");  Serial.print(sample_pitch_jack);
    Serial.print(" (");        Serial.print(cvVolts(sample_pitch_jack), 2);
    Serial.print(" V)  tone_cv "); Serial.print(cv_sample_select_adc);
    Serial.print(" (");        Serial.print(cvVolts(cv_sample_select_adc), 2);
    Serial.print(" V)  tune_knob "); Serial.print(sample_pitch_poti);
    Serial.print("  model ");  Serial.print(model);
    Serial.print("  note ");   Serial.print(oc.midi, 2);
    Serial.print("  breath "); Serial.print(oc.dyn, 2);
    Serial.print(" x ");       Serial.print(oc.cv_mul, 2);
    Serial.print("  squares oct "); Serial.print(sq_oct);
    Serial.print("  key "); Serial.print(ex.key);
    Serial.print("  wind "); Serial.print(oc.wind, 2);
    Serial.print("  phrase_in "); Serial.print(phrase_pin == 1 ? "PB22" : (phrase_pin == 2 ? "PA27" : "-"));
    Serial.print(" x"); Serial.println(phrase_edges);
  }


}
