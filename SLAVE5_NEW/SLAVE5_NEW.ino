#include <Arduino.h>
#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>

RF24 radio(9,10);

#define RELAY1_PIN 5
#define RELAY2_PIN 6

// Relay module ka type:
// 0 = HIGH dene pe relay ON hota hai  (startup pe pin LOW = relay OFF)
// 1 = LOW dene pe relay ON hota hai   (startup pe pin HIGH = relay OFF)
// Relay ulta chale (ON command pe OFF ho) to bas ye number badal do
#define RELAY_ACTIVE_LOW 0

#define RELAY_ON  (RELAY_ACTIVE_LOW ? LOW : HIGH)
#define RELAY_OFF (RELAY_ACTIVE_LOW ? HIGH : LOW)

// STAR: Slave-5 sirf apna address sunta hai (direct master se)
const uint64_t MASTER_TO_S5 = 0xF3F4F5F6F7F8LL;

#define CMD_PING          0      // master ka connection check, relay ko nahi chhedna
#define MASTER_TIMEOUT_MS 3500   // itni der master se kuch na mile = master lost

unsigned long lastMasterSeen = 0;
bool masterConnected = false;

struct Packet
{
  int32_t cmd;
  int32_t source;
};

Packet pkt;

bool blinkActive = false;
bool relayOn = false;   // blink ke time relay abhi ON hai ya nahi

unsigned long blinkStart = 0;
unsigned long lastBlink = 0;

void handleCommand(int cmd)
{
  if(cmd == 1)
  {
    blinkActive = false;

    digitalWrite(RELAY1_PIN, RELAY_ON);
    digitalWrite(RELAY2_PIN, RELAY_ON);

    Serial.println("Relay ON");
  }

  else if(cmd == 2)
  {
    blinkActive = false;

    digitalWrite(RELAY1_PIN, RELAY_OFF);
    digitalWrite(RELAY2_PIN, RELAY_OFF);

    Serial.println("Relay OFF");
  }

  else if(cmd == 3)
  {
    blinkActive = true;

    blinkStart = millis();
    lastBlink = millis();

    relayOn = false;   // blink OFF se shuru

    digitalWrite(RELAY1_PIN, RELAY_OFF);
    digitalWrite(RELAY2_PIN, RELAY_OFF);

    Serial.println("Blink Start");
  }
}

void setup()
{
  Serial.begin(115200);

  // Relay OFF at startup (pehle OFF level, phir OUTPUT, taaki start pe relay click na kare)
  digitalWrite(RELAY1_PIN, RELAY_OFF);
  digitalWrite(RELAY2_PIN, RELAY_OFF);

  pinMode(RELAY1_PIN, OUTPUT);
  pinMode(RELAY2_PIN, OUTPUT);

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

  radio.openReadingPipe(1, MASTER_TO_S5);

  radio.startListening();

  delay(50);   // radio settle hone do

  Serial.println("SLAVE5 READY");
}

void loop()
{
  // ACK master ko NRF24 hardware khud bhejta hai (auto-ACK)
  while (radio.available())
  {
    radio.read(&pkt, sizeof(pkt));

    lastMasterSeen = millis();

    if (!masterConnected)
    {
      masterConnected = true;
      Serial.println("MASTER CONNECTED");
    }

    if (pkt.cmd == CMD_PING)
    {
      continue;   // sirf ping tha, relay ko kuch nahi karna
    }

    Serial.println("CMD FROM MASTER");

    handleCommand(pkt.cmd);
  }

  if (masterConnected && millis() - lastMasterSeen >= MASTER_TIMEOUT_MS)
  {
    masterConnected = false;
    Serial.println("MASTER LOST");
  }

  if (blinkActive)
  {
    if (millis() - lastBlink >= 1000)
    {
      lastBlink = millis();

      relayOn = !relayOn;

      digitalWrite(RELAY1_PIN, relayOn ? RELAY_ON : RELAY_OFF);
      digitalWrite(RELAY2_PIN, relayOn ? RELAY_ON : RELAY_OFF);
    }

    if (millis() - blinkStart >= 12000)
    {
      blinkActive = false;

      digitalWrite(RELAY1_PIN, RELAY_OFF);
      digitalWrite(RELAY2_PIN, RELAY_OFF);

      Serial.println("Blink Complete");
    }
  }
}
