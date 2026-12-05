#include <Arduino.h>
#include <SPI.h>
#include <nRF24L01.h>
#include <RF24.h>
#include <SoftwareSerial.h>

#define SOFT_RX 2    // Arduino receives on D2
#define SOFT_TX 3    // Arduino transmits on D3

#define LAN_BAUD 9600     // LAN module (D2/D3) ka baud rate - LAN module ki setting mein bhi yahi hona chahiye

SoftwareSerial mySerial(SOFT_RX, SOFT_TX);

RF24 radio(9, 10);

// ================= MODE =================
// MODE_PING_TEST    = sirf ping test: commands band, har ping ka result print hoga
// MODE_COMMAND      = sirf command: ping bilkul band
// MODE_COMMAND_PING = command + background ping (sirf CONN/DISC print hoga)
#define MODE_PING_TEST     1
#define MODE_COMMAND       2
#define MODE_COMMAND_PING  3

#define MODE  MODE_COMMAND

// Timing (milliseconds)
#define SEND_ATTEMPTS    2     // ek packet radio pe kitni baar try karna hai
#define CONFIRM_ATTEMPTS 3     // slave confirm na kare to command kitni baar dobara bhejni hai
#define CONFIRM_DELAY_MS 20    // command ke baad slave ko chalane ka time, phir status poochho
#define PING_ATTEMPTS    2     // ping fail hone pe kitni baar try karna hai (1 = raw link quality dekhne ke liye)
#define RETRY_GAP_MS     20    // fail hone ke baad next try se pehle wait
#define SLAVE_GAP_MS     10    // ek slave ke baad agle slave ko bhejne se pehle gap
#define CMD_COOLDOWN_MS  100   // ek command poori hone ke baad agli se pehle gap
#define CMD_TIMEOUT_MS   200   // itni der koi naya byte na aaye to adhoori command hata do

// Connection check
#define PING_INTERVAL_MS 1000  // har 1 second slaves ko check karo
#define FAIL_LIMIT       3     // lagatar itne ping fail = slave disconnected

#define CMD_PING 0             // sirf connection check, slave relay ko nahi chhedta

// NRF24 Addresses (STAR: har slave ka apna address)
const uint64_t MASTER_TO_S1 = 0xE3E4E5E6E7E8LL;
const uint64_t MASTER_TO_S2 = 0xB3B4B5B6B7B8LL;
const uint64_t MASTER_TO_S3 = 0xC3C4C5C6C7C8LL;
const uint64_t MASTER_TO_S4 = 0xD3D4D5D6D7D8LL;
const uint64_t MASTER_TO_S5 = 0xF3F4F5F6F7F8LL;

struct Packet
{
  int32_t cmd;
  int32_t source;   // packet number
};

// Slave har ACK ke saath ye status wapas bhejta hai
struct Status
{
  int32_t lastCmd;   // aakhri command jo slave ne chalayi
  int32_t lastSeq;   // us command ka packet number
};

Status reply;              // aakhri ACK ke saath aaya slave ka status
bool replyValid = false;   // true = aakhri ACK ke saath status aaya

struct Slave
{
  uint64_t address;
  const char *name;
  int8_t connected;   // -1 = abhi pata nahi, 0 = disconnected, 1 = connected
  byte failCount;     // lagatar kitne ping fail hue
};

Slave slaves[] =
{
  { MASTER_TO_S1, "S1", -1, 0 },
  { MASTER_TO_S2, "S2", -1, 0 },
  { MASTER_TO_S3, "S3", -1, 0 },
  { MASTER_TO_S4, "S4", -1, 0 },
  { MASTER_TO_S5, "S5", -1, 0 },
};

const byte SLAVE_COUNT = sizeof(slaves) / sizeof(slaves[0]);

Packet txPacket;

// Har packet mein alag number, taaki do packet kabhi bilkul same na hon.
// NRF24 same PID + same data wale packet ko duplicate maan ke chhod deta hai
// (ACK phir bhi bhej deta hai), 4 slaves pe ye har round mein hota tha.
uint32_t packetCounter = 0;

char rxBuf[50];
byte indexPos = 0;
unsigned long lastCharTime = 0;   // aakhri byte kab aaya

unsigned long lastPingTime = 0;

// ==================================================
void clearBuffer()
{
  memset(rxBuf, 0, sizeof(rxBuf));
  indexPos = 0;
}

// Prints: |TAG|NAME|   e.g. |ACK|S1|  |CONN|S2|
void printStatus(const char *tag, const char *name)
{
  mySerial.print('|');
  mySerial.print(tag);
  mySerial.print('|');
  mySerial.print(name);
  mySerial.println('|');
}

// Ek slave ko packet bhejo.
// true = slave ke RADIO ne receive kiya (hardware ACK).
// ACK ke saath slave ka status aaye to wo 'reply' mein milta hai.
bool sendToSlave(byte i, int cmd, byte attempts)
{
  txPacket.cmd = cmd;
  txPacket.source = (int32_t)packetCounter++;   // har packet ka alag number

  replyValid = false;

  radio.openWritingPipe(slaves[i].address);

  for (byte attempt = 0; attempt < attempts; attempt++)
  {
    radio.flush_tx();
    radio.flush_rx();   // purana status hatao

    if (radio.write(&txPacket, sizeof(txPacket)))
    {
      if (radio.available())
      {
        radio.read(&reply, sizeof(reply));
        replyValid = true;
      }

      return true;
    }

    if (attempt + 1 < attempts)
    {
      delay(RETRY_GAP_MS);
    }
  }

  return false;
}

// Slave ka connection state update karo, change hone pe hi print karo
void updateStatus(byte i, bool ok)
{
  if (ok)
  {
    slaves[i].failCount = 0;

    if (slaves[i].connected != 1)
    {
      slaves[i].connected = 1;
      printStatus("CONN", slaves[i].name);
    }
  }
  else
  {
    if (slaves[i].failCount < FAIL_LIMIT)
    {
      slaves[i].failCount++;
    }

    if (slaves[i].failCount >= FAIL_LIMIT && slaves[i].connected != 0)
    {
      slaves[i].connected = 0;
      printStatus("DISC", slaves[i].name);
    }
  }
}

// Har slave ko ping bhejo (relay pe koi asar nahi)
void pingSlaves()
{
  for (byte i = 0; i < SLAVE_COUNT; i++)
  {
    if (i > 0)
    {
      delay(SLAVE_GAP_MS);
    }

    bool ok = sendToSlave(i, CMD_PING, PING_ATTEMPTS);

    if (MODE == MODE_PING_TEST)
    {
      // Prints: |PING|S1|OK|  ya  |PING|S1|FAIL|
      mySerial.print("|PING|");
      mySerial.print(slaves[i].name);
      mySerial.println(ok ? "|OK|" : "|FAIL|");
    }

    updateStatus(i, ok);
  }
}

// Command bhejo aur confirm karo ki slave ne use SACH MEIN chalaya.
// Sirf radio ka ACK kaafi nahi: slave ka Arduino reset/hang ho to bhi
// radio ACK bhej deta hai. Isliye command ke baad status poochhte hain.
bool sendAndConfirm(byte i, int cmd)
{
  for (byte t = 0; t < CONFIRM_ATTEMPTS; t++)
  {
    if (t > 0)
    {
      delay(RETRY_GAP_MS);
    }

    if (!sendToSlave(i, cmd, SEND_ATTEMPTS))
    {
      continue;   // radio tak hi nahi pahunchi, dobara bhejo
    }

    int32_t sentSeq = txPacket.source;

    delay(CONFIRM_DELAY_MS);   // slave ko command chalane ka time

    // Status poochho: slave batayega usne aakhri kaunsi command chalayi
    if (sendToSlave(i, CMD_PING, SEND_ATTEMPTS) && replyValid && reply.lastSeq == sentSeq)
    {
      return true;   // slave ne confirm kiya
    }
  }

  return false;
}

void sendCommand(int cmd)
{
  bool ack[SLAVE_COUNT];
  bool anyAck = false;

  for (byte i = 0; i < SLAVE_COUNT; i++)
  {
    if (i > 0)
    {
      delay(SLAVE_GAP_MS);
    }

    ack[i] = sendAndConfirm(i, cmd);

    if (ack[i])
    {
      anyAck = true;
    }
  }

  mySerial.println(anyAck ? "|TX|OK|" : "|TX|FAIL|");

  for (byte i = 0; i < SLAVE_COUNT; i++)
  {
    printStatus(ack[i] ? "ACK" : "MISS", slaves[i].name);
  }

  // CONN/DISC sirf tab jab background ping bhi chal raha ho
  if (MODE == MODE_COMMAND_PING)
  {
    for (byte i = 0; i < SLAVE_COUNT; i++)
    {
      updateStatus(i, ack[i]);
    }
  }

  delay(CMD_COOLDOWN_MS);
}

// ==================================================
void readmySerialCommand()
{
  // Buffer mein adhoori ya kharab command padi hai aur CMD_TIMEOUT_MS se
  // kuch nahi aaya: use hata do, warna wo agli command se jud ke galat
  // command bana deti hai (jaise "|C|6" + "|C|4|12|" = ON chal jana)
  if (indexPos > 0 && millis() - lastCharTime >= CMD_TIMEOUT_MS)
  {
    mySerial.println("|CMD|ERROR|");   // command samajh nahi aayi, dobara bhejo
    clearBuffer();
  }

  while (mySerial.available())
  {
    char c = mySerial.read();

    lastCharTime = millis();

    if (c == '\r' || c == '\n' || c == '\0' || c == ' ')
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
      sendCommand(1);
      clearBuffer();
    }
    else if (strstr(rxBuf, "|C|5|"))
    {
      mySerial.println("|CMD|OFF|");
      sendCommand(2);
      clearBuffer();
    }
    else if (strstr(rxBuf, "|C|4|12|"))
    {
      mySerial.println("|CMD|TIMER|");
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
  mySerial.begin(LAN_BAUD);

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
  radio.enableAckPayload();      // ACK ke saath slave ka status lene ke liye
  radio.setAutoAck(true);

  radio.setChannel(108);
  radio.setDataRate(RF24_250KBPS);
  radio.setPALevel(RF24_PA_HIGH);
  radio.setRetries(15, 15);

  // Master sirf bhejta hai, isliye hamesha TX mode
  radio.stopListening();

  // Packet number random se shuru, taaki master restart ke baad
  // slave ke paas pada purana number galti se match na ho jaye
  randomSeed(analogRead(A0) ^ micros());
  packetCounter = random(1, 0x7FFFFFFFL);

  delay(50);   // radio settle hone do

  clearBuffer();

  mySerial.println("|MASTER|READY|");

  if (MODE == MODE_PING_TEST)
  {
    mySerial.println("|PING|TEST|MODE|");
  }
}

// ==================================================
void loop()
{
  if (MODE != MODE_PING_TEST)
  {
    readmySerialCommand();
  }

  // Har PING_INTERVAL_MS pe slaves check karo (MODE_COMMAND mein ping band)
  if (MODE != MODE_COMMAND && millis() - lastPingTime >= PING_INTERVAL_MS)
  {
    lastPingTime = millis();
    pingSlaves();
  }
}
