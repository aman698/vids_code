#include <Arduino.h>
#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>

RF24 radio(9,10);

#define RELAY1_PIN 5
#define RELAY2_PIN 6

const uint64_t S1_TO_S2 = 0xB3B4B5B6B7B8;

struct Packet
{
  int32_t cmd;
  int32_t source;
};

Packet pkt;

bool blinkActive = false;
bool relayState = false;

unsigned long blinkStart = 0;
unsigned long lastBlink = 0;

void sendACK()
{
  Packet ack;

  ack.cmd = 99;
  ack.source = 2;

  radio.stopListening();

  radio.openWritingPipe(S1_TO_S2);

  radio.flush_tx();

  bool ok = radio.write(&ack, sizeof(ack));
  if(!ok){
    Serial.println("ACK FAIL");
  }

  delay(5);

  radio.openReadingPipe(0, S1_TO_S2);

  radio.startListening();
}

void handleCommand(int cmd)
{
  if(cmd == 1)
  {
    blinkActive = false;

    digitalWrite(RELAY1_PIN,LOW);
    digitalWrite(RELAY2_PIN,LOW);

    Serial.println("Relay ON");
  }

  else if(cmd == 2)
  {
    blinkActive = false;

    digitalWrite(RELAY1_PIN,HIGH);
    digitalWrite(RELAY2_PIN,HIGH);

    Serial.println("Relay OFF");
  }

  else if(cmd == 3)
  {
    blinkActive = true;

    blinkStart = millis();
    lastBlink = millis();

    relayState = true;

    digitalWrite(RELAY1_PIN,HIGH);
    digitalWrite(RELAY2_PIN,HIGH);

    Serial.println("Blink Start");
  }
}
void setup()
{
  Serial.begin(115200);

  pinMode(RELAY1_PIN, OUTPUT);
  pinMode(RELAY2_PIN, OUTPUT);

  digitalWrite(RELAY1_PIN, HIGH);
  digitalWrite(RELAY2_PIN, HIGH);

  if (!radio.begin())
  {
    Serial.println("NRF ERROR");

    while (1);
  }

  delay(1000);

  radio.powerUp();
  delay(10);

  radio.flush_tx();
  radio.flush_rx();

  radio.enableDynamicPayloads();
  radio.setAutoAck(true);

  radio.setChannel(108);
  radio.setDataRate(RF24_250KBPS);
  radio.setPALevel(RF24_PA_HIGH);
  radio.setRetries(15, 15);

  radio.openReadingPipe(0, S1_TO_S2);

  radio.startListening();

  Serial.println("SLAVE2 READY");
}


void loop()
{
  if (radio.available())
  {
    radio.read(&pkt, sizeof(pkt));
    radio.flush_rx();

    Serial.println("CMD FROM SLAVE1");

    handleCommand(pkt.cmd);

    delay(50);

    sendACK();

    // Ensure radio returns to RX mode
    radio.openReadingPipe(0, S1_TO_S2);
    radio.startListening();
  }

  if (blinkActive)
  {
    if (millis() - lastBlink >= 1000)
    {
      lastBlink = millis();

      relayState = !relayState;

      digitalWrite(RELAY1_PIN, relayState);
      digitalWrite(RELAY2_PIN, relayState);
    }

    if (millis() - blinkStart >= 12000)
    {
      blinkActive = false;

      digitalWrite(RELAY1_PIN, HIGH);
      digitalWrite(RELAY2_PIN, HIGH);

      Serial.println("Blink Complete");
    }
  }
}