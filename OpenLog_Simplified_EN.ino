/*
 12-3-09
 Nathan Seidle
 SparkFun Electronics 2012

 OpenLog hardware and firmware are released under the Creative Commons Share Alike v3.0 license.
 http://creativecommons.org/licenses/by-sa/3.0/
 Feel free to use, distribute, and sell varients of OpenLog. All we ask is that you include
 attribution of 'Based on OpenLog by SparkFun'.

 OpenLog is based on the work of Bill Greiman and sdfatlib: http://code.google.com/p/sdfatlib/

 OpenLog is a simple serial logger based on the ATmega328 running at 16MHz.

 STAT1 LED is sitting on PD5 (Arduino D5) - toggles when character is received
 STAT2 LED is sitting on PB5 (Arduino D13) - toggles when SPI writes happen

 LED Flashing errors @ 2Hz:
 No SD card - 3 blinks

 Input voltage on VCC can be 3.3 to 12V. Input voltage on RX-I pin must not exceed 6V. Output
 voltage on TX-O pin will not be greater than 3.3V.

 v3 Blackbox edition

 ==================================================================
 FINAL SIMPLIFIED VERSION (custom build)
 ==================================================================

 Changes compared to the original firmware:

 1. SINGLE ETERNAL FILE: the firmware always writes to the file named
    LOG_FILENAME (LOG.TXT by default). If the file does not exist it is
    created; if it exists, data is appended to the end. The firmware never
    creates new files. The only way to start a fresh log is to delete or
    rename LOG.TXT on the card manually.

 2. NO EEPROM: the file counter and baud rate storage have been removed.
    The serial speed is set by the LOG_BAUD constant below, at compile time.

 3. NO CONFIG.TXT: config file reading and writing have been removed.

 4. SLEEP MODE REMOVED: the device no longer sleeps when idle. Idle current
    is higher (~15mA instead of ~1.55mA), but this does not matter when
    powered from the flight controller. Tail-of-log protection is kept:
    the buffer is flushed to the card when idle for longer than
    MAX_IDLE_TIME_MSEC, and once per MAX_TIME_BEFORE_SYNC_MSEC during a
    continuous data stream.

 Uploading: the sketch must live in a folder named OpenLog_Simplified.
 Libraries: SdFat and SerialPort from the SparkFun OpenLog repository.
 Board: Arduino Uno (ATmega328 @ 16 MHz), upload via Optiboot at 115200.
 The sketch must fit within 32256 bytes.
 ==================================================================
*/

#include <SdFat.h>    //We do not use the built-in SD.h file because it calls Serial.print
#include <SerialPort.h> //This is a new/beta library written by Bill Greiman. You rock Bill!

SerialPort<0, 800, 0> NewSerial;
//This is a very important buffer declaration. This sets the <port #, rx size, tx size>. We set
//the TX buffer to zero because we will be spending most of our time needing to buffer the
//incoming (RX) characters.
//1100 fails on card init and causes FAT table corruption
//1000 works on light,
//900 works on light and is able to create config file

//Debug turns on (1) or off (0) a bunch of verbose debug statements. Normally use (0)
//#define DEBUG  1
#define DEBUG  0

//======================= USER SETTINGS =======================

//Log file name. Must be in 8.3 format: up to 8 characters for the name,
//up to 3 for the extension, uppercase letters and digits only.
#define LOG_FILENAME "LOG.TXT"

//UART speed. Set once here, at compile time. Range: 300 to 1000000.
#define LOG_BAUD 115200

//Min and max limits for the LOG_BAUD check (service values)
#define BAUD_MIN  300
#define BAUD_MAX  1000000

//======================================================================

//STAT1 is a general LED and indicates serial traffic
#define STAT1  5 //On PORTD
#define STAT1_PORT  PORTD
#define STAT2  5 //On PORTB
#define STAT2_PORT  PORTB
const byte statled1 = 5;  //This is the normal status LED
const byte statled2 = 13; //This is the SPI LED, indicating SD traffic

//Blinking LED error codes
#define ERROR_SD_INIT    3
#define ERROR_CARD_INIT   6
#define ERROR_VOLUME_INIT 7
#define ERROR_ROOT_INIT   8
#define ERROR_FILE_OPEN   9

Sd2Card card;
SdVolume volume;
SdFile currentDirectory;

//Handle errors by printing the error type and blinking LEDs in certain way
//The function will never exit - it loops forever inside blink_error
void systemError(byte error_type) {
    NewSerial.print(F("Error "));
    switch (error_type) {
    case ERROR_CARD_INIT:
        NewSerial.print(F("card.init"));
        blink_error(ERROR_SD_INIT);
        break;
    case ERROR_VOLUME_INIT:
        NewSerial.print(F("volume.init"));
        blink_error(ERROR_SD_INIT);
        break;
    case ERROR_ROOT_INIT:
        NewSerial.print(F("root.init"));
        blink_error(ERROR_SD_INIT);
        break;
    case ERROR_FILE_OPEN:
        NewSerial.print(F("file.open"));
        blink_error(ERROR_SD_INIT);
        break;
    }
}

void setup(void) {
    pinMode(statled1, OUTPUT);

    //Setup UART: speed is set by the LOG_BAUD constant, no EEPROM is read
    NewSerial.begin(LOG_BAUD);
    if (LOG_BAUD < 500) { // check for slow baud rates
        //There is an error in the Serial library for lower than 500bps.
        //This fixes it. See issue 163: https://github.com/sparkfun/OpenLog/issues/163
        // redo USART baud rate configuration
        UBRR0 = (F_CPU / (16UL * LOG_BAUD)) - 1;
        UCSR0A &= ~_BV(U2X0);
    }
    NewSerial.print(F("1"));

    //Setup SD & FAT
    if (!card.init(SPI_FULL_SPEED))
        systemError(ERROR_CARD_INIT);
    if (!volume.init(&card))
        systemError(ERROR_VOLUME_INIT);
    currentDirectory.close(); //We close the cD before opening root. This comes from QuickStart example. Saves 4 bytes.
    if (!currentDirectory.openRoot(&volume))
        systemError(ERROR_ROOT_INIT);

    NewSerial.print(F("2"));
}

void loop(void) {
    append_file(LOG_FILENAME);

    while(1); //We should never get this far
}

//This is the most important function of the device. These loops have been tweaked as much as possible.
//Modifying this loop may negatively affect how well the device can record at high baud rates.
//Appends a stream of serial data to a given file
//Assumes the currentDirectory variable has been set before entering the routine
void append_file(char* file_name) {
    SdFile workingFile;

    // O_CREAT - create the file if it does not exist
    // O_APPEND - seek to the end of the file prior to each write
    // O_WRITE - open for write
    // If the file does not exist it will be created; if it exists, we append
    // to the end. The firmware never creates new numbered files.
    if (!workingFile.open(&currentDirectory, file_name, O_CREAT | O_APPEND | O_WRITE))
        systemError(ERROR_FILE_OPEN);

    if (workingFile.fileSize() == 0) {
        //This is a trick to make sure first cluster is allocated - found in Bill's example/beta code
        workingFile.rewind();
        workingFile.sync();
    }

#if DEBUG
    NewSerial.print(F("\nLogging to file: "));
    NewSerial.println(file_name);
#endif

    NewSerial.print(F("<")); //give a different prompt to indicate no echoing
    digitalWrite(statled1, HIGH); //Turn on indicator LED

    const byte LOCAL_BUFF_SIZE = 128; //This is the 2nd buffer. It pulls from the larger NewSerial buffer as quickly as possible.
    byte localBuffer[LOCAL_BUFF_SIZE];

    const uint16_t MAX_IDLE_TIME_MSEC = 500; //The number of milliseconds before unit syncs on idle
    const uint16_t MAX_TIME_BEFORE_SYNC_MSEC = 1000; //Periodic sync during a continuous stream
    uint32_t lastSyncTime = millis(); //Keeps track of the last time the file was synced

    //Start recording incoming characters
    while (1) { //Infinite loop

        byte n = NewSerial.read(localBuffer, sizeof(localBuffer)); //Read characters from global buffer into the local buffer
        if (n > 0) {
            workingFile.write(localBuffer, n); //Record the buffer to the card

            STAT1_PORT ^= (1 << STAT1); //Toggle the STAT1 LED each time we record the buffer

            //Periodic sync once per second: safety net in case power is cut
            //while the data stream is running non-stop
            if ((millis() - lastSyncTime) > MAX_TIME_BEFORE_SYNC_MSEC) {
                //This is here to make sure a log is recorded in the instance
                //where the user is throwing non-stop data at the unit from power on to forever
                workingFile.sync(); //Sync the card
                lastSyncTime = millis();
            }
        }
        //No characters received?
        //If no data for more than 500 ms, flush the buffer to the card.
        //Sleep mode has been removed, so no power saving is applied here,
        //but the tail-of-log protection remains.
        else if ((millis() - lastSyncTime) > MAX_IDLE_TIME_MSEC) {
            workingFile.sync(); //Sync the card

            STAT1_PORT &= ~(1 << STAT1); //Turn off stat LED

            lastSyncTime = millis(); //Reset the last sync time to now
        }
    }
}

//The following are system functions needed for basic operation
//=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=

//Blinks the status LEDs to indicate a type of error
void blink_error(byte ERROR_TYPE) {
    while (1) {
        for (int x = 0; x < ERROR_TYPE; x++) {
            digitalWrite(statled1, HIGH);
            delay(200);
            digitalWrite(statled1, LOW);
            delay(200);
        }

        delay(2000);
    }
}

//End core system functions
//=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
