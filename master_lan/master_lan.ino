#include <Arduino.h>
#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>
#include <SoftwareSerial.h>

#define SOFT_RX 2    // Arduino receives on D2
#define SOFT_TX 3    // Arduino transmits on D3

SoftwareSerial mySerial(SOFT_RX, SOFT_TX);
#define BTN_ON     6
#define BTN_OFF    4
#define BTN_TIMER  5

RF24 radio(9, 10);

// NRF24 Addresses
const uint64_t MASTER_TO_S1  = 0xE6E6E6E6E6E6LL;
const uint64_t ACK_TO_MASTER = 0xA1A2A3A4A5A6LL;

struct Packet
{
  int32_t cmd;
  int32_t source;
};

Packet txPacket;
Packet rxPacket;

char rxBuf[50];
byte indexPos = 0;

// ==================================================
void clearBuffer()
{
  memset(rxBuf, 0, sizeof(rxBuf));
  indexPos = 0;
}

void waitForACKs()
{
  bool ackS1 = false;
  bool ackS2 = false;

  radio.flush_rx();
  radio.startListening();

  unsigned long startTime = millis();

  while (millis() - startTime < 3000)
  {
    while (radio.available())
    {
      radio.read(&rxPacket, sizeof(rxPacket));

      if (rxPacket.source == 1)
      {
        ackS1 = true;
        mySerial.println("|ACK|S1|");
      }

      if (rxPacket.source == 2)
      {
        ackS2 = true;
        mySerial.println("|ACK|S2|");
      }
    }

    if (ackS1 && ackS2)
    {
      break;
    }
  }

  radio.stopListening();

  if (!ackS1)
  {
    mySerial.println("|MISS|S1|");
  }

  if (!ackS2)
  {
    mySerial.println("|MISS|S2|");
  }
}

void sendCommand(int cmd)
{
  txPacket.cmd = cmd;
  txPacket.source = 0;

  radio.stopListening();

  radio.flush_tx();

  bool ok = radio.write(&txPacket, sizeof(txPacket));

  if (ok)
  {
    mySerial.println("|TX|OK|");
    waitForACKs();
  }
  else
  {
    mySerial.println("|TX|FAIL|");

    radio.flush_tx();
  }
}

// ==================================================
void processCommand(int cmd)
{
  sendCommand(cmd);
}

// ==================================================
void readmySerialCommand()
{
  while (mySerial.available())
  {
    char c = mySerial.read();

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
      mySerial.println("|CMD|ON|");
      processCommand(1);
      clearBuffer();
    }
    else if (strstr(rxBuf, "|C|5|"))
    {
      mySerial.println("|CMD|OFF|");
      processCommand(2);
      clearBuffer();
    }
    else if (strstr(rxBuf, "|C|4|12|"))
    {
      mySerial.println("|CMD|TIMER|");
      processCommand(3);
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
  pinMode(BTN_ON, INPUT_PULLUP);
  pinMode(BTN_OFF, INPUT_PULLUP);
  pinMode(BTN_TIMER, INPUT_PULLUP);

  mySerial.begin(115200);

  delay(2000);

  if (!radio.begin())
  {
    mySerial.println("|NRF|ERROR|");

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

  radio.openWritingPipe(MASTER_TO_S1);
  radio.openReadingPipe(0, ACK_TO_MASTER);

  radio.stopListening();

  clearBuffer();

  mySerial.println("|MASTER|READY|");
}

// ==================================================
void loop()
{
  if (digitalRead(BTN_ON) == LOW)
  {
    processCommand(1);
    delay(300);
  }

  if (digitalRead(BTN_OFF) == LOW)
  {
    processCommand(2);
    delay(300);
  }

  if (digitalRead(BTN_TIMER) == LOW)
  {
    processCommand(3);
    delay(300);
  }

  readmySerialCommand();
}