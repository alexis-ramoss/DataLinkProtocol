// RCOM 2026/2027
//
// Link layer protocol implementation

#include "link_layer.h"
#include "serial_port.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

// MISC
#define _POSIX_SOURCE 1 // POSIX compliant source
#define BUF_SIZE 256

#define FLAG 0x7E
#define A_SENDER 0x03
#define A_RECEIVER 0x01
#define C_SET 0x03
#define C_UA 0x07
#define C_RR0 0xAA
#define C_RR1 0xAB
#define C_REJ0 0x54
#define C_REJ1 0x55
#define C_DISC 0x0B
#define C_I0 0x00
#define C_I1 0x80

#define UA_STATE_START 0
#define UA_STATE_FLAG_RCV 1
#define UA_STATE_A 2
#define UA_STATE_C_RCV 3
#define UA_STATE_BCC 4
#define UA_STATE_STOP 5

#define SET_STATE_START 0
#define SET_STATE_FLAG_RCV 1
#define SET_STATE_A 2
#define SET_STATE_C_RCV 3
#define SET_STATE_BCC 4
#define SET_STATE_STOP 5

#define I_STATE_START 0
#define I_STATE_FLAG_RCV 1
#define I_STATE_A 2
#define I_STATE_C_RCV 3
#define I_STATE_BCC1 4
#define I_STATE_DATA 5

#define I_STATE_BCC2 6
#define I_STATE_STOP 7

#define R_STATE_START 0
#define R_STATE_FLAG_RCV 1
#define R_STATE_A 2
#define R_STATE_C_RCV 3
#define R_STATE_BCC 4
#define R_STATE_STOP 5

#define FALSE 0
#define TRUE 1

int alarmEnabled = FALSE;
int alarmCount = 0;

// Alarm function handler.
// This function will run whenever the signal SIGALRM is received.
void alarmHandler(int signal)
{
    alarmEnabled = FALSE;
    alarmCount++;

    printf("Alarm #%d received\n", alarmCount);
}

////////////////////////////////////////////////
// LLOPEN
////////////////////////////////////////////////
int llOpenTx(LinkLayer llParameters)
{
    // ----------------------------------------------------
    // This example code shows how to open the serial port and send a string.
    // TODO: Adapt and extend this code according to the specifications of the project.
    // ----------------------------------------------------

    if (openSerialPort(llParameters.serialPort, llParameters.baudRate) < 0)
    {
        perror("openSerialPort");
        return -1;
    }

    printf("Serial port %s opened\n", llParameters.serialPort);

    // Connection establishment
    unsigned char establish_bytes[5];

    establish_bytes[0] = establish_bytes[4] = FLAG;
    establish_bytes[1] = A_SENDER;
    establish_bytes[2] = C_SET;
    establish_bytes[3] = A_SENDER ^ C_SET;
    
    int bytes;
    unsigned char byte;

    // Set alarm function handler.
    // Install the function signal to be automatically invoked when the timer expires,
    // invoking in its turn the user function alarmHandler
    struct sigaction act = {0};
    act.sa_handler = &alarmHandler;
    if (sigaction(SIGALRM, &act, NULL) == -1)
    {
        perror("sigaction");
        exit(1);
    }

    printf("Alarm configured\n");

    int flag = UA_STATE_START;

    while (flag != UA_STATE_STOP && alarmCount < 4)
    {
        if (alarmEnabled == FALSE)
        {
            bytes = writeBytesSerialPort(establish_bytes, 5);
            printf("Establishment bytes written to serial port\n");

            alarm(3); // Set alarm to be triggered in 3s
            alarmEnabled = TRUE;
        }

        bytes = readByteSerialPort(&byte);
        if (bytes <= 0) continue;

        switch(flag) {
            case UA_STATE_START :
            if (byte == FLAG) {
                    flag = UA_STATE_FLAG_RCV;
                }
            break;

            case UA_STATE_FLAG_RCV :
            if (byte == A_SENDER) {
                    flag = UA_STATE_A;
                }
            else flag = UA_STATE_START;
            break;

            case UA_STATE_A :
            if (byte == C_UA) {
                    flag = UA_STATE_C_RCV;
                }
            else flag = UA_STATE_START;
            break;

            case UA_STATE_C_RCV :
            if (byte == (A_SENDER^C_UA)) {
                    flag = UA_STATE_BCC;
                }
            else flag = UA_STATE_START;
            break;

            case UA_STATE_BCC :
            if (byte == FLAG) {
                    flag = UA_STATE_STOP;
                    alarm(0);
                }
            else flag = UA_STATE_START;
            break;
        }
    }

    printf("Connection established!\n");

    // Create string to send
    unsigned char buf[BUF_SIZE] = {0};

    for (int i = 0; i < BUF_SIZE; i++)
    {
        buf[i] = 'a' + i % 26;
    }

    // In non-canonical mode, '\n' does not end the writing.
    // Test this condition by placing a '\n' in the middle of the buffer.
    // The whole buffer must be sent even with the '\n'.
    buf[5] = '\n';

    bytes = writeBytesSerialPort(buf, BUF_SIZE);
    printf("%d bytes written to serial port\n", bytes);

    // Wait until all bytes have been written to the serial port
    sleep(1);

    // Close serial port
    if (closeSerialPort() < 0)
    {
        perror("closeSerialPort");
        return -1;
    }

    printf("Serial port %s closed\n", llParameters.serialPort);

    return 0;
}

int llOpenRx(LinkLayer llParameters)
{
    // ----------------------------------------------------
    // This example code shows how to open the serial port and receive a string.
    // TODO: Adapt and extend this code according to the specifications of the project.
    // ----------------------------------------------------

    if (openSerialPort(llParameters.serialPort, llParameters.baudRate) < 0)
    {
        perror("openSerialPort");
        return -1;
    }

    printf("Serial port %s opened\n", llParameters.serialPort);

    // Connection establishment
    int flag = UA_STATE_START;

    unsigned char byte;

    while (flag != UA_STATE_STOP) {
        switch(flag) {
            case UA_STATE_START :
            readByteSerialPort(&byte);
            if (byte == FLAG) {
                    flag = UA_STATE_FLAG_RCV;
                }
            printf("start");
            break;

            case UA_STATE_FLAG_RCV :
            readByteSerialPort(&byte);
            if (byte == A_SENDER) {
                    flag = UA_STATE_A;
                }
            else flag = UA_STATE_START;
            break;

            case UA_STATE_A :
            readByteSerialPort(&byte);
            if (byte == C_SET) {
                    flag = UA_STATE_C_RCV;
                }
            else flag = UA_STATE_START;
            break;

            case UA_STATE_C_RCV :
            readByteSerialPort(&byte);
            if (byte == (A_SENDER^C_SET)) {
                    flag = UA_STATE_BCC;
                }
            else flag = UA_STATE_START;
            break;

            case UA_STATE_BCC :
            readByteSerialPort(&byte);
            if (byte == FLAG) {
                    flag = UA_STATE_STOP;
                }
            else flag = UA_STATE_START;
            break;
        }
    }

    unsigned char establish_bytes[5];

    establish_bytes[0] = establish_bytes[4] = FLAG;
    establish_bytes[1] = A_SENDER;
    establish_bytes[2] = C_UA;
    establish_bytes[3] = A_SENDER ^ C_UA;

    int bytes;
    bytes = writeBytesSerialPort(establish_bytes, 5);
    printf("Establishment bytes written to serial port\n");

    printf("Connection established!");

    // Read from serial port until the 'z' char is received.

    // NOTE: This while() cycle is a simple example showing how to read from the serial port.
    // It must be changed in order to respect the specifications of the protocol indicated in the Lab guide.

    // TODO: Save the received bytes in a buffer array and print it at the end of the program.
    volatile int STOP = FALSE;
    int nBytesBuf = 0;

    while (STOP == FALSE)
    {
        // Read one byte from serial port.
        // NOTE: You must check how many bytes were actually read by reading the return value.
        // In this example, we assume that the byte is always read, which may not be true.
        unsigned char byte;
        bytes = readByteSerialPort(&byte);
        nBytesBuf += bytes;

        printf("Byte received: %c\n", byte);

        if (byte == 'z')
        {
            printf("Received 'z' char. Stop reading from serial port.\n");
            STOP = TRUE;
        }
    }

    printf("Total bytes received: %d\n", nBytesBuf);

    // Close serial port
    if (closeSerialPort() < 0)
    {
        perror("closeSerialPort");
        return -1;
    }

    printf("Serial port %s closed\n", llParameters.serialPort);

    return 0;
}


////////////////////////////////////////////////
// LLSEND
////////////////////////////////////////////////
int llSend(const unsigned char *buf, int bufSize)
{
    unsigned char packet[BUF_SIZE] = {0};

    packet[0] = FLAG;
    packet[1] = A_SENDER;
    packet[2] = C_I0;
    packet[3] = A_SENDER ^ C_I0;

    unsigned char bcc2 = 0;

    for (int i = 0; i < bufSize; i++)
    {
        packet[4 + i] = buf[i];
        bcc2 ^= buf[i];
    }

    packet[4 + bufSize] = bcc2;
    packet[5 + bufSize] = FLAG;

    int bytes;
    bytes = writeBytesSerialPort(packet, 6 + bufSize);

    return 0;
}

////////////////////////////////////////////////
// LLRECEIVE
////////////////////////////////////////////////
int llReceive(unsigned char *packet)
{
    unsigned char frame[BUF_SIZE] = {0};
    int bytes;
    unsigned char byte;

    int flag = I_STATE_START;

    int bcc2 = 0;

    while (flag != I_STATE_STOP)
    {
        bytes = readByteSerialPort(&byte);
        if (bytes <= 0) continue;

        switch(flag) {
            case I_STATE_START :
            if (byte == FLAG) {
                    flag = I_STATE_FLAG_RCV;
                }
            break;

            case I_STATE_FLAG_RCV :
            if (byte == A_SENDER) {
                    flag = I_STATE_A;
                }
            else flag = I_STATE_START;
            break;

            case I_STATE_A :
            if (byte == C_I0) {
                    flag = I_STATE_C_RCV;
                }
            else flag = I_STATE_START;
            break;

            case I_STATE_C_RCV :
            if (byte == (A_SENDER^C_I0)) {
                    flag = I_STATE_BCC1;
                }
            else flag = I_STATE_START;
            break;

            case I_STATE_BCC1 :
                for (int i = 0; i < BUF_SIZE; i++)
                {
                    packet[i] = byte;
                    bytes = readByteSerialPort(&byte);
                    bcc2 ^= byte;
                }
                flag = I_STATE_DATA;
                break;

            case I_STATE_DATA :
                if (byte == bcc2) {
                        flag = I_STATE_STOP;
                    }
                else flag = I_STATE_BCC2;
                break;
            
            case I_STATE_BCC2 :
                if (byte == FLAG) {
                        flag = I_STATE_STOP;
                }
                else flag = I_STATE_START;
                break;
        }
    }

    return 0;
}

////////////////////////////////////////////////
// LLCLOSE
////////////////////////////////////////////////
int llCloseTx()
{
    // TODO: Implement this function

    return 0;
}

int llCloseRx()
{
    // TODO: Implement this function

    return 0;
}
