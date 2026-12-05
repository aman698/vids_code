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

// Timer (|C|4|12|): relay BLINK_TIMES baar ON aur BLINK_TIMES baar OFF hoga
#define BLINK_TIMES       12     // 12 baar ON + 12 baar OFF
#define BLINK_INTERVAL_MS 1000   // har ON aur har OFF 1 second -> total 24 second

// STAR: Slave-5 sirf apna address sunta hai (direct master se)
const uint64_t MASTER_TO_S5 = 0xF3F4F5F6F7F8LL;

#define CMD_PING          0      // master ka ping / status check, relay ko nahi chhedna
#define MASTER_TIMEOUT_MS 3500   // itni der master se kuch na mile = master lost

unsigned long lastMasterSeen = 0;
bool masterConnected = false;

struct Packet
{
  int32_t cmd;
  int32_t source;   // master ka packet number
};

// Ye status har ACK ke saath master ko wapas jata hai,
// taaki master confirm kar sake ki command is slave ne sach mein chalayi
struct Status
{
  int32_t lastCmd;   // aakhri command jo is slave ne chalayi
  int32_t lastSeq;   // us command ka packet number
};

Packet pkt;
Status status = { -1, -1 };

bool blinkActive = false;
bool relayOn = false;
byte blinkCount = 0;          // timer mein ab tak kitni baar ON hua
unsigned long lastBlink = 0;

void setRelays(bool on)
{
  digitalWrite(RELAY1_PIN, on ? RELAY_ON : RELAY_OFF);
  digitalWrite(RELAY2_PIN, on ? RELAY_ON : RELAY_OFF);
  relayOn = on;
}

// Agle ACK ke saath jaane wala status load karo
void loadAckStatus()
{
  radio.flush_tx();
  radio.writeAckPayload(1, &status, sizeof(status));
}

void handleCommand(int cmd)
{
  if (cmd == 1)
  {
    blinkActive = false;
    setRelays(true);
    Serial.println("Relay ON");
  }
  else if (cmd == 2)
  {
    blinkActive = false;
    setRelays(false);
    Serial.println("Relay OFF");
  }
  else if (cmd == 3)
  {
    blinkActive = true;
    blinkCount = 1;          // pehla ON abhi turant
    lastBlink = millis();
    setRelays(true);
    Serial.println("Blink Start");
  }
}

// Timer chal raha ho to har BLINK_INTERVAL_MS pe relay ON/OFF karo
void updateBlink()
{
  if (!blinkActive || millis() - lastBlink < BLINK_INTERVAL_MS)
  {
    return;
  }

  lastBlink = millis();

  if (relayOn)
  {
    setRelays(false);

    if (blinkCount >= BLINK_TIMES)
    {
      blinkActive = false;
      Serial.println("Blink Complete");
    }
  }
  else
  {
    setRelays(true);
    blinkCount++;
  }
}

void setup()
{
  // Relay OFF at startup (pehle OFF level, phir OUTPUT, taaki start pe relay click na kare)
  digitalWrite(RELAY1_PIN, RELAY_OFF);
  digitalWrite(RELAY2_PIN, RELAY_OFF);

  pinMode(RELAY1_PIN, OUTPUT);
  pinMode(RELAY2_PIN, OUTPUT);

  Serial.begin(115200);

  delay(200);   // NRF24 ko power-on ke baad thoda time chahiye

  if (!radio.begin())
  {
    Serial.println("NRF ERROR");

    while (1);
  }

  radio.powerUp();
  delay(5);
  radio.flush_tx();
  radio.flush_rx();

  radio.enableDynamicPayloads();
  radio.enableAckPayload();      // ACK ke saath status master ko bhejne ke liye
  radio.setAutoAck(true);

  radio.setChannel(108);
  radio.setDataRate(RF24_250KBPS);
  radio.setPALevel(RF24_PA_HIGH);
  radio.setRetries(15, 15);

  radio.openReadingPipe(1, MASTER_TO_S5);

  radio.startListening();

  loadAckStatus();   // startListening ke BAAD hi load karna hai

  Serial.println("SLAVE5 READY");
}

void loop()
{
  while (radio.available())
  {
    radio.read(&pkt, sizeof(pkt));

    lastMasterSeen = millis();

    if (!masterConnected)
    {
      masterConnected = true;
      Serial.println("MASTER CONNECTED");
    }

    if (pkt.cmd != CMD_PING)
    {
      Serial.println("CMD FROM MASTER");

      handleCommand(pkt.cmd);

      status.lastCmd = pkt.cmd;
      status.lastSeq = pkt.source;
    }

    loadAckStatus();   // agle ACK ke saath naya status master ko jayega
  }

  if (masterConnected && millis() - lastMasterSeen >= MASTER_TIMEOUT_MS)
  {
    masterConnected = false;
    Serial.println("MASTER LOST");
  }

  updateBlink();
}
