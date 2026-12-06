# Simplified Blackbox firmware for the OpenLog



This modified version of OpenLog(Atmega 328p). The only available baud rate, which defaults to 500000.

You will find a zip file containing the required libraries, the source-code and the compiled hex file on the "releases" page above.

You'll need to copy the required libraries to your Arduino IDE's library path in order to build this from source. 
Copy the inner libs/SdFat and libs/SerialPort folders to your libraries folder directly.

To flash the firmware to the OpenLog, you can use an FTDI programmer or USBasp




Changes compared to the original firmware:

SINGLE ETERNAL FILE: the firmware always writes to the file named
LOG_FILENAME (LOG.TXT by default). If the file does not exist it is
created; if it exists, data is appended to the end. The firmware never
creates new files. 
For each new flight, you need to delete this file manually so that a new one is created.

NO EEPROM: the file counter and baud rate storage have been removed.
The serial speed is set by the LOG_BAUD constant below, at compile time(default is 500000).

NO CONFIG.TXT: config file reading and writing have been removed.

SLEEP MODE REMOVED: the device no longer sleeps when idle. Idle current
is higher (~15mA instead of ~1.55mA), but this does not matter when
powered from the flight controller. Tail-of-log protection is kept:
the buffer is flushed to the card when idle for longer than
MAX_IDLE_TIME_MSEC, and once per MAX_TIME_BEFORE_SYNC_MSEC during a
continuous data stream.

It is strongly recommended to solder a 10–20 μF capacitor to the 3.3 V power line on the Openloger board (behind the regulator 5->3.3v).


In Betaflight: you need to change the port speed to 500000 via the command-line interface using the command:  
*serial N(uart-1) rxtx 115200 115200 115200 500000  
save*  
Set the recording frequency in the “BlackBox” settings to 1 kHz.
