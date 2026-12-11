// Test sketch for the GamePort MIDI lines (31250 baud, 8N1, TTL level).
// Flash it instead of gameport-adapter.ino. Open the Serial Monitor (any baud,
// newline line ending) and use these commands:
//   t <hex bytes>   transmit bytes on GamePort pin 12 (Arduino D5), e.g. "t 90 40 7f"
//   od 0|1          pulse polarity for "init": 0 = high pulse from low (default), 1 = low pulse from high-Z
//   pw <us>         set trigger pulse width for "init" (default 20)
//   init            send the FFB Pro start-up sequence (trigger pulses on GamePort 3 + MIDI data)
//   ac 1 | ac 0     autocenter on / off (run "init" first)
//   start|stop|free <id>   effect operation for an effect id
//   r               listen on GamePort pin 15 (Arduino D9) for ~2 s and dump received bytes
// The ATmega32U4 has no hardware UART on D5/D9, so both directions are bit-banged.

static const uint8_t PIN_TX = 5; // GamePort 12 (MIDI out of the PC = input of the joystick)
static const uint8_t PIN_RX = 9; // GamePort 15 (MIDI in of the PC = output of the joystick)
static const uint8_t PIN_TRIGGER = A0; // GamePort 3 (X1 trigger), used for the init pulses
static const uint16_t BIT_US = 32; // 1 / 31250 baud

// D5 = PC6 on the ATmega32U4. Direct port access keeps the bit time close to 32 us;
// digitalWrite() alone adds ~4 us per bit and would give only ~27 kBaud.
static inline void txLevel(bool high) {
  if (high) {
    PORTC |= _BV(6);
  } else {
    PORTC &= ~_BV(6);
  }
}

static void sendByte(uint8_t b) {
  noInterrupts();
  txLevel(false); // start bit
  delayMicroseconds(BIT_US - 1);
  for (uint8_t i = 0; i < 8; i++) {
    txLevel((b >> i) & 1);
    delayMicroseconds(BIT_US - 1);
  }
  txLevel(true); // stop bit
  delayMicroseconds(BIT_US);
  interrupts();
}

// Waits for a start bit and samples in the middle of each bit. Returns -1 on timeout.
static int receiveByte(uint32_t timeoutMs) {
  const uint32_t start = millis();
  while (digitalRead(PIN_RX) == HIGH) {
    if (millis() - start > timeoutMs) {
      return -1;
    }
  }
  noInterrupts();
  delayMicroseconds(BIT_US + BIT_US / 2);
  uint8_t b = 0;
  for (uint8_t i = 0; i < 8; i++) {
    b |= digitalRead(PIN_RX) << i;
    delayMicroseconds(BIT_US);
  }
  interrupts();
  return b;
}

static void listen() {
  Serial.println(F("Listening for 2 s..."));
  const uint32_t start = millis();
  uint16_t count = 0;
  while (millis() - start < 2000) {
    const int b = receiveByte(50);
    if (b >= 0) {
      Serial.print(b < 16 ? "0" : "");
      Serial.print(b, HEX);
      Serial.print(' ');
      count++;
    }
  }
  Serial.print(F("\n"));
  Serial.print(count);
  Serial.println(F(" byte(s) received"));
}

static void transmit(const String &args) {
  uint8_t n = 0;
  for (int i = 0; i < (int)args.length();) {
    while (i < (int)args.length() && args[i] == ' ') {
      i++;
    }
    const int sp = args.indexOf(' ', i);
    const int end = sp < 0 ? args.length() : sp;
    if (end > i) {
      sendByte((uint8_t)strtol(args.substring(i, end).c_str(), nullptr, 16));
      n++;
    }
    i = end;
  }
  Serial.print(F("Sent "));
  Serial.print(n);
  Serial.println(F(" byte(s)"));
}

static void sendBytes(const uint8_t *data, uint8_t len) {
  while (len--) {
    sendByte(*data++);
  }
}

static uint16_t pulseWidthUs = 20;
// false: idle low, pulse high (like the normal Sidewinder read trigger)
// true: idle high-Z, pulse driven low (open-drain style, as the DDR toggling in adapt-ffb-joy suggests)
static bool openDrainPulse = false;

static void pulses(uint8_t count) {
  while (count--) {
    if (openDrainPulse) {
      pinMode(PIN_TRIGGER, OUTPUT);
      digitalWrite(PIN_TRIGGER, LOW);
      delayMicroseconds(pulseWidthUs);
      pinMode(PIN_TRIGGER, INPUT);
    } else {
      digitalWrite(PIN_TRIGGER, HIGH);
      delayMicroseconds(pulseWidthUs);
      digitalWrite(PIN_TRIGGER, LOW);
    }
    delayMicroseconds(100);
  }
}

// Start-up sequence of the Sidewinder Force Feedback Pro as documented by the
// adapt-ffb-joy project (https://github.com/irtnog/adapt-ffb-joy, MIT-style license,
// (C) 2012 Tero Loimuneva, (C) 2013 Saku Kekkonen). Pulse timings are taken from there;
// the pulse width of 20 us is our assumption and may need tuning.
static void initFfb() {
  static const uint8_t progChange[] = {0xc5, 0x01};
  static const uint8_t reset[] = {0xf0, 0x00, 0x01, 0x0a, 0x01, 0x10, 0x05, 0x6b, 0xf7};
  static const uint8_t mem1[] = {0xb5, 0x40, 0x7f, 0xa5, 0x72, 0x57, 0xb5, 0x44, 0x7f, 0xa5, 0x3c, 0x43,
                                 0xb5, 0x48, 0x7f, 0xa5, 0x7e, 0x00, 0xb5, 0x4c, 0x7f, 0xa5, 0x04, 0x00,
                                 0xb5, 0x50, 0x7f, 0xa5, 0x02, 0x00, 0xb5, 0x54, 0x7f, 0xa5, 0x02, 0x00,
                                 0xb5, 0x58, 0x7f, 0xa5, 0x00, 0x7e, 0xb5, 0x5c, 0x7f, 0xa5, 0x3c, 0x00,
                                 0xb5, 0x60, 0x7f};
  static const uint8_t mem2[] = {0xa5, 0x14, 0x65, 0xb5, 0x64, 0x7f, 0xa5, 0x7e, 0x6b, 0xb5, 0x68, 0x7f,
                                 0xa5, 0x36, 0x00, 0xb5, 0x6c, 0x7f, 0xa5, 0x28, 0x00, 0xb5, 0x70, 0x7f,
                                 0xa5, 0x66, 0x4c, 0xb5, 0x74, 0x7f, 0xa5, 0x7e, 0x01};

  digitalWrite(PIN_TRIGGER, LOW);
  delay(100);
  pulses(1);
  delay(7);
  pulses(4);
  delay(35);
  pulses(3);
  delay(14);
  pulses(2);
  delay(78);
  pulses(2);
  delay(4);
  pulses(3);
  delay(59);
  pulses(2);

  sendBytes(progChange, sizeof(progChange));
  delay(20);
  sendBytes(reset, sizeof(reset));
  delay(57);
  sendBytes(mem1, sizeof(mem1));
  sendBytes(mem2, sizeof(mem2));
  Serial.println(F("FFB init sequence sent"));
  pinMode(PIN_TRIGGER, OUTPUT);
  digitalWrite(PIN_TRIGGER, LOW);
}

static void autoCenter(bool enable) {
  static const uint8_t on[] = {0xc5, 0x01};
  static const uint8_t off[] = {0xb5, 0x7c, 0x7f, 0xa5, 0x7f, 0x00, 0xc5, 0x06};
  sendBytes(on, sizeof(on));
  if (!enable) {
    delay(70);
    sendBytes(off, sizeof(off));
  }
  Serial.println(enable ? F("Autocenter on") : F("Autocenter off"));
}

// Effect operations: 0x20 = start, 0x30 = stop, 0x10 = free.
static void effectOperation(uint8_t operation, uint8_t id) {
  const uint8_t cmd[] = {0xb5, operation, id};
  sendBytes(cmd, sizeof(cmd));
  Serial.println(F("Effect operation sent"));
}

void setup() {
  pinMode(PIN_TRIGGER, OUTPUT);
  digitalWrite(PIN_TRIGGER, LOW);
  pinMode(PIN_TX, OUTPUT);
  digitalWrite(PIN_TX, HIGH); // idle high
  pinMode(PIN_RX, INPUT_PULLUP);
  Serial.begin(115200);
  while (!Serial) {
  }
  Serial.println(F("ffb-midi-test ready. Commands: init, ac 0|1, start|stop|free <id>, t <hex bytes>, r"));
}

void loop() {
  if (!Serial.available()) {
    return;
  }
  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.startsWith("t ")) {
    transmit(line.substring(2));
  } else if (line == "r") {
    listen();
  } else if (line == "od 0" || line == "od 1") {
    openDrainPulse = line[3] == '1';
    Serial.println(openDrainPulse ? F("Pulse: idle high-Z, low pulse") : F("Pulse: idle low, high pulse"));
  } else if (line.startsWith("pw ")) {
    pulseWidthUs = constrain(line.substring(3).toInt(), 1, 16000);
    Serial.print(F("Pulse width us: "));
    Serial.println(pulseWidthUs);
  } else if (line == "init") {
    initFfb();
  } else if (line == "ac 1" || line == "ac 0") {
    autoCenter(line[3] == '1');
  } else if (line.startsWith("start ")) {
    effectOperation(0x20, (uint8_t)line.substring(6).toInt());
  } else if (line.startsWith("stop ")) {
    effectOperation(0x30, (uint8_t)line.substring(5).toInt());
  } else if (line.startsWith("free ")) {
    effectOperation(0x10, (uint8_t)line.substring(5).toInt());
  } else if (line.length()) {
    Serial.println(F("Unknown command"));
  }
}
