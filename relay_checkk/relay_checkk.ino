// Twilight Rev 2.2. Bench test with mains and lamp disconnected.
const uint8_t relayPin = 2;

void setup() {
  digitalWrite(relayPin, LOW);
  pinMode(relayPin, OUTPUT);
  Serial.begin(9600);
}

void loop() {
  digitalWrite(relayPin, LOW);
  Serial.println(F("Relay OFF"));
  delay(2000);
  digitalWrite(relayPin, HIGH);
  Serial.println(F("Relay ON"));
  delay(2000);
}
