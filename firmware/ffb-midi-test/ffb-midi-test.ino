// Test sketch for the GamePort MIDI lines (31250 baud, 8N1, TTL level).
// Flash it instead of gameport-adapter.ino. Open the Serial Monitor (any baud,
// newline line ending) and use these commands:
//   t <hex bytes>   transmit bytes on GamePort pin 12 (Arduino D5), e.g. "t 90 40 7f"
//   r               listen on GamePort pin 15 (Arduino D9) for ~2 s and dump received bytes
// The ATmega32U4 has no hardware UART on D5/D9, so both directions are bit-banged.

static const uint8_t PIN_TX = 5; // GamePort 12 (MIDI out of the PC = input of the joystick)
static const uint8_t PIN_RX = 9; // GamePort 15 (MIDI in of the PC = output of the joystick)
static const uint16_t BIT_US = 32; // 1 / 31250 baud

static void sendByte(uint8_t b) {
  noInterrupts();
  digitalWrite(PIN_TX, LOW); // start bit
  delayMicroseconds(BIT_US);
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(PIN_TX, (b >> i) & 1);
    delayMicroseconds(BIT_US);
  }
  digitalWrite(PIN_TX, HIGH); // stop bit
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

void setup() {
  pinMode(PIN_TX, OUTPUT);
  digitalWrite(PIN_TX, HIGH); // idle high
  pinMode(PIN_RX, INPUT_PULLUP);
  Serial.begin(115200);
  while (!Serial) {
  }
  Serial.println(F("ffb-midi-test ready. Commands: t <hex bytes>, r"));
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
  } else if (line.length()) {
    Serial.println(F("Unknown command"));
  }
}
