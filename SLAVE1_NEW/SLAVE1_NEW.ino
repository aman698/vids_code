#include <Arduino.h>
#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>

RF24 radio(9,10);

#define RELAY1_PIN 5
#define RELAY2_PIN 6

const uint64_t MASTER_TO_S1  = 0xE6E6E6E6E6E6;
const uint64_t S1_TO_S2      = 0xB3B4B5B6B7B8;
const uint64_t ACK_TO_MASTER = 0xA1A2A3A4A5A6;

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

void sendACKtoMaster(int sourceID)
{
  Packet ack;

  ack.cmd = 99;
  ack.source = sourceID;

  radio.stopListening();

  radio.openWritingPipe(ACK_TO_MASTER);

  radio.flush_tx();

  bool ok = radio.write(&ack,sizeof(ack));
  if(!ok){
    Serial.println("ACK TO MASTER FAIL");
  }

  delay(5);

  radio.openReadingPipe(0,MASTER_TO_S1);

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

    Serial.println("Timer Blink Start");
  }
}

void forwardToSlave2(int cmd)
{
  Packet data;

  data.cmd = cmd;
  data.source = 1;

  radio.stopListening();

  radio.openWritingPipe(S1_TO_S2);

  radio.flush_tx();

  bool ok = radio.write(&data, sizeof(data));
  if(!ok){
    Serial.println("SEND TO S2 FAIL");
  }

  radio.openReadingPipe(0, S1_TO_S2);

  radio.startListening();

  unsigned long t = millis();

  while (millis() - t < 2000)
  {
    while (radio.available())
    {
      Packet ack2;

      radio.read(&ack2, sizeof(ack2));

      if (ack2.source == 2)
      {
        Serial.println("ACK Slave-2");

        sendACKtoMaster(2);

        radio.flush_rx();
        radio.flush_tx();

        radio.openReadingPipe(0, MASTER_TO_S1);

        radio.startListening();

        return;
      }
    }
  }
  Serial.println("Slave-2 ACK Timeout");
  radio.flush_rx();
  radio.flush_tx();
  radio.openReadingPipe(0, MASTER_TO_S1);
  radio.startListening();
}


void setup()
{
  Serial.begin(115200);

  pinMode(RELAY1_PIN, OUTPUT);
  pinMode(RELAY2_PIN, OUTPUT);

  // Relay OFF at startup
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

  radio.openReadingPipe(0, MASTER_TO_S1);

  radio.startListening();

  Serial.println("SLAVE1 READY");
}

void loop()
{
  if (radio.available())
  {
    radio.read(&pkt, sizeof(pkt));

    Serial.println("CMD FROM MASTER");

    handleCommand(pkt.cmd);

    delay(50);

    forwardToSlave2(pkt.cmd);

    delay(20);

    sendACKtoMaster(1);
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
    }
  }
}