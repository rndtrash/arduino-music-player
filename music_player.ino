#pragma GCC optimize("-O2")

#include "music.h"
//#include "korobeyniki.h"
//#include "plug_in_baby.h"
#include "wet_hands.h"

const uint8_t PIN_CH1 = 9;   // Левый канал (Timer1)
const uint8_t PIN_CH2 = 11;  // Правый канал (Timer2)

const uint8_t PIN_CNT1 = 5;
const uint8_t PIN_CNT2 = 6;
const uint8_t PIN_CNT3 = 7;

volatile bool isPlaying = true;
volatile uint16_t stepDurationTicks = 100;
volatile uint16_t tickCounter = 0;
volatile uint16_t songStep = 0;

volatile uint16_t leftChannelVolume = 0xFFFF;
volatile uint8_t leftChannelDuty = 255;

void setup() {
  Serial.begin(115200);
  pinMode(PIN_CH1, OUTPUT);
  pinMode(PIN_CH2, OUTPUT);
  pinMode(PIN_CNT1, OUTPUT);
  pinMode(PIN_CNT2, OUTPUT);
  pinMode(PIN_CNT3, OUTPUT);

  Serial.println(pgm_read_word(&g_MusicLines[0].l.freq));

  setupAllTimers();
}

void loop() {
  // Низкоприоритетное чтение команд по UART (1 байт)
  if (Serial.available() > 0) {
    char cmd = Serial.read();
    switch (cmd) {
      case '+':
        if (!isPlaying) {
          resumeSound();
          isPlaying = true;
        }
        break;

      case '-':
        if (isPlaying) {
          isPlaying = false;
          pauseSound();
        }
        break;

      case 'k':
        isPlaying = false;
        resetState();
        break;

      case '\r':
      case '\n':
        break;
      default:
        Serial.print('?');
        break;
    }
    if (cmd == '1') {
      isPlaying = true;
    } else if (cmd == '0') {
      isPlaying = false;
      killSound();
    }
  }
}

// Прерывание Timer0: срабатывает ровно 1 раз в миллисекунду (1000 Гц)
ISR(TIMER0_COMPA_vect) {
  noInterrupts();

  if (isPlaying) {
    tickCounter++;
    if (tickCounter >= g_MusicStepTicks) {
      tickCounter = 0;
      onSequencerStep();  // Читаем и запускаем следующую строку мелодии
    }
  }
  // Обрабатываем затухание независимо от того, играет ли сейчас песня
  processDecay();

  interrupts();
}

static uint16_t lastLeftChannelVolume = 0xFFFF;

void resetState() {
  tickCounter = 0;
  songStep = 0;
  lastLeftChannelVolume = 0;
  killSound();
}

void pauseSound() {
  lastLeftChannelVolume = leftChannelVolume;
  setDutyCh1(lastLeftChannelVolume >> 8);
}

void resumeSound() {
  setDutyCh1(lastLeftChannelVolume >> 8);
}

inline void killSound() {
  setFreqCh1(0);
  setFreqCh2(0);
}

inline void processDecay() {
  setDutyCh1(leftChannelVolume >> 8);
  if (leftChannelVolume > g_LeftChannelDecay) {
    leftChannelVolume -= g_LeftChannelDecay;
  } else {
    leftChannelVolume = 0;
  }
}

void onSequencerStep() {
  digitalWrite(PIN_CNT3, (songStep & 0x1) > 0 ? HIGH : LOW);
  digitalWrite(PIN_CNT2, (songStep & 0x2) > 0 ? HIGH : LOW);
  digitalWrite(PIN_CNT1, (songStep & 0x4) > 0 ? HIGH : LOW);

  Line currentLine;
  memcpy_P(&currentLine, &g_MusicLines[songStep], sizeof(currentLine));

  playNoteLeft(currentLine.l);
  playNoteRight(currentLine.r);

  songStep = (songStep + 1) % g_MusicLength;
}

inline void playNoteLeft(const Note n) {
  switch (n.command) {
    case C_PLAY:
      setFreqCh1(n.freq);
      leftChannelVolume = 0xFFFF;
      break;

    case C_KILL:
      setFreqCh1(0);
      leftChannelVolume = 0;
      break;

    case C_HOLD:
    default:
      break;
  }
}

inline void playNoteRight(const Note n) {
  switch (n.command) {
    case C_PLAY:
      setFreqCh2(n.freq);
      break;

    case C_KILL:
      setFreqCh2(0);
      break;

    case C_HOLD:
    default:
      break;
  }
}

void setupAllTimers() {
  noInterrupts();

  //  Timer0 (8-бит) под тик 1 мс (1000 Гц)
  TCCR0A = (1 << WGM01);               // Режим CTC
  TCCR0B = (1 << CS01) | (1 << CS00);  // Предделитель 64
  OCR0A = 249;
  TIMSK0 = (1 << OCIE0A);

  // Timer1 (16-бит, Пин 9) в Режим 14: Fast PWM, TOP = ICR1
  TCCR1A = (1 << WGM11);
  TCCR1B = (1 << WGM13) | (1 << WGM12);

  // Timer2 (8-бит, Пин 11) в Режим CTC
  TCCR2A = (1 << WGM21);
  TCCR2B = 0;

  interrupts();
}

void setFreqCh1(uint16_t freq) {
  if (freq == 0) {
    TCCR1A &= ~(1 << COM1A1);
    digitalWrite(PIN_CH1, LOW);
    return;
  }

  uint16_t top = (2000000UL / freq) - 1;

  if (TCNT1 >= top) TCNT1 = 0;

  ICR1 = top;
  OCR1A = ((uint32_t)(top + 1) * leftChannelDuty) >> 8;

  if (leftChannelDuty > 0 && leftChannelDuty < 255) {
    TCCR1A |= (1 << COM1A1);
  }

  TCCR1B = (TCCR1B & 0b11111000) | (1 << CS11);
}

void setDutyCh1(uint8_t duty) {
  leftChannelDuty = duty;

  if (duty == 0) {
    TCCR1A &= ~(1 << COM1A1);
    PORTB &= ~(1 << PB1);
    return;
  }
  if (duty == 255) {
    TCCR1A &= ~(1 << COM1A1);
    PORTB |= (1 << PB1);
    return;
  }

  OCR1A = ((uint32_t)(ICR1 + 1) * duty) >> 8;
  TCCR1A |= (1 << COM1A1);
}

void setFreqCh2(uint16_t freq) {
  if (freq == 0) {
    TCCR2A &= ~(1 << COM2A0);
    digitalWrite(PIN_CH2, LOW);
    return;
  }
  TCCR2A |= (1 << COM2A0);
  TCCR2B = (TCCR2B & 0b11111000) | (1 << CS22) | (1 << CS20); // Предделитель 128
  OCR2A = (62500UL / freq) - 1;
}
