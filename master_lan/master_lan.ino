#include <Arduino.h>
#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>

RF24 radio(9, 10);

// Timing (milliseconds)
#define SEND_ATTEMPTS    3     // ek slave ko fail hone pe kitni baar try karna hai
#define RETRY_GAP_MS     20    // fail hone ke baad next try se pehle wait
#define SLAVE_GAP_MS     10    // S1 aur S2 ko bhejne ke beech gap
#define CMD_COOLDOWN_MS  100   // ek command poori hone ke baad agli se pehle gap

// NRF24 Addresses (STAR: har slave ka apna address)
const uint64_t MASTER_TO_S1 = 0xE6E6E6E6E6E6LL;
const uint64_t MASTER_TO_S2 = 0xB3B4B5B6B7B8LL;

struct Packet
{
  int32_t cmd;
  int32_t source;
};

Packet txPacket;

char rxBuf[50];
byte indexPos = 0;

// ==================================================
void clearBuffer()
{
  memset(rxBuf, 0, sizeof(rxBuf));
  indexPos = 0;
}

// Ek slave ko packet bhejo.
// true = slave ne receive kiya (NRF24 hardware auto-ACK)
bool sendToSlave(uint64_t address)
{
  radio.openWritingPipe(address);

  for (byte attempt = 0; attempt < SEND_ATTEMPTS; attempt++)
  {
    radio.flush_tx();

    if (radio.write(&txPacket, sizeof(txPacket)))
    {
      return true;
    }

    delay(RETRY_GAP_MS);
  }

  return false;
}

void sendCommand(int cmd)
{
  txPacket.cmd = cmd;
  txPacket.source = 0;

  bool ackS1 = sendToSlave(MASTER_TO_S1);

  delay(SLAVE_GAP_MS);

  bool ackS2 = sendToSlave(MASTER_TO_S2);

  Serial.println((ackS1 || ackS2) ? "|TX|OK|" : "|TX|FAIL|");
  Serial.println(ackS1 ? "|ACK|S1|" : "|MISS|S1|");
  Serial.println(ackS2 ? "|ACK|S2|" : "|MISS|S2|");

  delay(CMD_COOLDOWN_MS);
}

// ==================================================
void readSerialCommand()
{
  while (Serial.available())
  {
    char c = Serial.read();

    if (c == '\r' || c == '\n' || c == '\0')
    {
      continue;
    }

    if (indexPos < sizeof(rxBuf) - 1)
    {
      rxBuf[indexPos++] = c;
      rxBuf[indexPos] = 0;
    }

    if (strstr(rxBuf, "|C|6|"))
    {
      Serial.println("|CMD|ON|");
      sendCommand(1);
      clearBuffer();
    }
    else if (strstr(rxBuf, "|C|5|"))
    {
      Serial.println("|CMD|OFF|");
      sendCommand(2);
      clearBuffer();
    }
    else if (strstr(rxBuf, "|C|4|12|"))
    {
      Serial.println("|CMD|TIMER|");
      sendCommand(3);
      clearBuffer();
    }

    if (indexPos >= sizeof(rxBuf) - 1)
    {
      clearBuffer();
    }
  }
}

// ==================================================
void setup()
{
  Serial.begin(115200);

  delay(2000);

  if (!radio.begin())
  {
    Serial.println("|NRF|ERROR|");

    while (1);
  }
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

  // Master sirf bhejta hai, isliye hamesha TX mode
  radio.stopListening();

  delay(50);   // radio settle hone do

  clearBuffer();

  Serial.println("|MASTER|READY|");
}

// ==================================================
void loop()
{
  readSerialCommand();
}
