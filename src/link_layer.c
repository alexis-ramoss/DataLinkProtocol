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

#define MAX_TRIES 5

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

    // // Create string to send
    // unsigned char buf[BUF_SIZE] = {0};

    // for (int i = 0; i < BUF_SIZE; i++)
    // {
    //     buf[i] = 'a' + i % 26;
    // }

    // // In non-canonical mode, '\n' does not end the writing.
    // // Test this condition by placing a '\n' in the middle of the buffer.
    // // The whole buffer must be sent even with the '\n'.
    // buf[5] = '\n';

    // bytes = writeBytesSerialPort(buf, BUF_SIZE);
    // printf("%d bytes written to serial port\n", bytes);

    // // Wait until all bytes have been written to the serial port
    // sleep(1);

    // // Close serial port
    // if (closeSerialPort() < 0)
    // {
    //     perror("closeSerialPort");
    //     return -1;
    // }

    // printf("Serial port %s closed\n", llParameters.serialPort);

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

    printf("Connection accepted!");

    // Read from serial port until the 'z' char is received.

    // NOTE: This while() cycle is a simple example showing how to read from the serial port.
    // It must be changed in order to respect the specifications of the protocol indicated in the Lab guide.

    // TODO: Save the received bytes in a buffer array and print it at the end of the program.
    // volatile int STOP = FALSE;
    // int nBytesBuf = 0;

    // while (STOP == FALSE)
    // {
    //     // Read one byte from serial port.
    //     // NOTE: You must check how many bytes were actually read by reading the return value.
    //     // In this example, we assume that the byte is always read, which may not be true.
    //     unsigned char byte;
    //     bytes = readByteSerialPort(&byte);
    //     nBytesBuf += bytes;

    //     printf("Byte received: %c\n", byte);

    //     if (byte == 'z')
    //     {
    //         printf("Received 'z' char. Stop reading from serial port.\n");
    //         STOP = TRUE;
    //     }
    // }

    // printf("Total bytes received: %d\n", nBytesBuf);

    

    // // Close serial port
    // if (closeSerialPort() < 0)
    // {
    //     perror("closeSerialPort");
    //     return -1;
    // }

    // printf("Serial port %s closed\n", llParameters.serialPort);

    return 0;
}


////////////////////////////////////////////////
// LLSEND
////////////////////////////////////////////////
int llSend(const unsigned char *buf, int bufSize)
{
    unsigned char packet[BUF_SIZE] = {0};

    //keep track of the location of the buffer for each Info frame 0/1
    int bufIt0 = 0;
    int bufIt1 = 0;

    unsigned char bcc2;
    int bytes = 0;

    int currIt = 0;

    //keep track of which Info frame is currently to be written
    int currI = 0;
    int changeI = FALSE;

    while (bufIt0 < bufSize && bufIt1 < bufSize)
    {
        //build frame
        packet[0] = FLAG;
        packet[1] = A_SENDER;
        if (currI == 0) packet[2] = C_I0;
        else packet[2] = C_I1;
        packet[3] = A_SENDER ^ packet[2];

        bcc2 = 0;

        int i;
        for (i = 0; i < BUF_SIZE && (currIt+i) < bufSize; i++)
        {
            packet[4 + i] = buf[i+currIt];
            bcc2 ^= buf[i+currIt];
        }

        if (currI == 0) bufIt0 += i;
        else bufIt1 += i;

        packet[4 + bufSize] = bcc2;
        packet[5 + bufSize] = FLAG;


        bytes += writeBytesSerialPort(packet, 6 + bufSize);

        //read response
        struct sigaction act = {0};
        act.sa_handler = &alarmHandler;
        sigaction(SIGALRM, &act, NULL);

        int accepted;
        int tries = 0;
        int success = FALSE;
        int flag = R_STATE_START;
        unsigned char byte;
        unsigned char expectedRR = (currI == 0) ? C_RR1 : C_RR0;
        unsigned char rej = (currI == 0) ? C_REJ0 : C_REJ1;

        alarmCount = 0;
        alarm(3);
        alarmEnabled = TRUE;

        while (success == FALSE)
        {
            if (alarmEnabled == FALSE)
            {
                if (tries++ >= MAX_TRIES)
                {
                    alarm(0);
                    return -1;
                }
                bytes += writeBytesSerialPort(packet, 6 + bufSize);
                flag = R_STATE_START;
                alarm(3);
                alarmEnabled = TRUE;
            }

            int res = readByteSerialPort(&byte);
            if (res <= 0)
            {
                continue;
            }

            switch (flag)
            {
                case R_STATE_START:
                    if (byte == FLAG)
                    {
                        flag = R_STATE_FLAG_RCV;
                    }
                    else continue;
                    break;

                case R_STATE_FLAG_RCV:
                    if (byte == A_SENDER)
                    {
                        flag = R_STATE_A;
                    }
                    else if (byte == FLAG)
                    {
                        flag = R_STATE_FLAG_RCV;
                    }
                    else
                    {
                        flag = R_STATE_START;
                        continue;
                    }
                    break;

                case R_STATE_A:
                    if (byte == expectedRR)
                    {
                        flag = R_STATE_C_RCV;
                        accepted = TRUE;
                    }
                    else if (byte == rej){
                        flag = R_STATE_C_RCV;
                        accepted = FALSE;
                    }
                    else if (byte == FLAG)
                    {
                        flag = R_STATE_FLAG_RCV;
                    }
                    else
                    {
                        flag = R_STATE_START;
                    }
                    break;

                case R_STATE_C_RCV:
                    if ((byte == (A_SENDER ^ expectedRR) && accepted == TRUE) || (byte == (A_SENDER ^ rej) && accepted == FALSE))
                    {
                        flag = R_STATE_BCC;
                    }
                    else if (byte == FLAG)
                    {
                        flag = R_STATE_FLAG_RCV;
                    }
                    else
                    {
                        flag = R_STATE_START;
                    }
                    break;

                case R_STATE_BCC:
                    if (byte == FLAG)
                    {
                        flag = R_STATE_STOP;
                    }
                    else
                    {
                        flag = R_STATE_START;
                    }
                    break;
            }

            if (accepted == FALSE)
            {
                if (tries >= MAX_TRIES)
                {
                    alarm(0);
                    return -1;
                }
                alarm(0);
                bytes += writeBytesSerialPort(packet, 6 + bufSize);
                tries++;
                flag = R_STATE_START;
                alarm(3);
                alarmEnabled = TRUE;
            }
        }

        currI ^= changeI;
    }

    return bytes;
}

////////////////////////////////////////////////
// LLRECEIVE
////////////////////////////////////////////////
int llReceive(unsigned char *packet)
{
    int bytes = 0;
    unsigned char byte;
    
    int flag;
    int bcc2;

    flag = I_STATE_START;

    bcc2 = 0;

    int readSuccess = FALSE;
    int currI;

    int tries = 0;

    while (readSuccess == FALSE && tries++ < MAX_TRIES){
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
                else flag = I_STATE_STOP;
                break;

                case I_STATE_A :
                    if (byte == C_I0)
                    {
                        currI = 0;
                        flag = I_STATE_C_RCV;
                    }
                    else if (byte == C_I1)
                    {
                        currI = 1;
                        flag = I_STATE_C_RCV;
                    }
                    else flag = I_STATE_STOP;
                    break;

                case I_STATE_C_RCV :
                    if ((byte == (A_SENDER ^ C_I0) && currI == 0) || (byte == (A_SENDER ^ C_I1) && currI == 1))
                    {
                        flag = I_STATE_BCC1;
                    }
                else flag = I_STATE_STOP;
                break;

                case I_STATE_BCC1 :
                    for (int i = 0; i < BUF_SIZE && flag != I_STATE_DATA; i++)
                    {
                        packet[i] = byte;
                        bytes += readByteSerialPort(&byte);
                        if (byte == bcc2) {
                            flag = I_STATE_DATA;
                        }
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
                        readSuccess = TRUE;
                        flag = I_STATE_STOP;
                    }
                    else flag = I_STATE_STOP;
                    break;
            }
        }
    }

    //build response
    unsigned char response[5];

    response[0] = FLAG;
    response[1] = A_SENDER;
    if (readSuccess == FALSE)
    {
        if (currI == 0) response[2] = C_REJ0;
        else response[2] = C_REJ1;
    }
    else {
        if (currI == 0) response[2] = C_RR1;
        else response[2] = C_RR0;
    }
    response[3] = A_SENDER ^ response[2];
    response[4] = FLAG;

    writeBytesSerialPort(response, 5);

    return bytes;
}

////////////////////////////////////////////////
// LLCLOSE
////////////////////////////////////////////////
int llCloseTx()
{
    // Connection closing
    unsigned char closing_bytes[5];

    closing_bytes[0] = closing_bytes[4] = FLAG;
    closing_bytes[1] = A_SENDER;
    closing_bytes[2] = C_DISC;
    closing_bytes[3] = A_SENDER ^ C_DISC;
    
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

    alarmCount = 0;
    alarm(3);
    alarmEnabled = TRUE;

    int flag = UA_STATE_START;

    while (flag != UA_STATE_STOP && alarmCount < 4)
    {
        if (alarmEnabled == FALSE)
        {
            bytes = writeBytesSerialPort(closing_bytes, 5);
            printf("Disconnect bytes written to serial port\n");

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
            if (byte == C_DISC) {
                    flag = UA_STATE_C_RCV;
                }
            else flag = UA_STATE_START;
            break;

            case UA_STATE_C_RCV :
            if (byte == (A_SENDER^C_DISC)) {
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

    closing_bytes[2] = C_UA;
    closing_bytes[3] = A_SENDER ^ C_UA;
    
    bytes = writeBytesSerialPort(closing_bytes, 5);
    printf("UA bytes written to serial port\n");

    // Close serial port
    if (closeSerialPort() < 0)
    {
        perror("closeSerialPort");
        return -1;
    }

    printf("Connection closed!\n");

    return 0;
}

int llCloseRx()
{
    // Connection closing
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

    alarmCount = 0;
    alarm(3);
    alarmEnabled = TRUE;

    int flag = UA_STATE_START;

    while (flag != UA_STATE_STOP && alarmCount < 4)
    {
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
            if (byte == C_DISC) {
                    flag = UA_STATE_C_RCV;
                }
            else flag = UA_STATE_START;
            break;

            case UA_STATE_C_RCV :
            if (byte == (A_SENDER^C_DISC)) {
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
        unsigned char closing_bytes[5];

        closing_bytes[0] = closing_bytes[4] = FLAG;
        closing_bytes[1] = A_SENDER;
        closing_bytes[2] = C_DISC;
        closing_bytes[3] = A_SENDER ^ C_DISC;

        if (alarmEnabled == FALSE)
        {
            bytes = writeBytesSerialPort(closing_bytes, 5);
            printf("Disconnect bytes written to serial port\n");

            alarm(3); // Set alarm to be triggered in 3s
            alarmEnabled = TRUE;
        }
    }

    alarmCount = 0;
    alarm(3);
    alarmEnabled = TRUE;

    while(flag != UA_STATE_STOP && alarmCount < 4){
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

    // Close serial port
    if (closeSerialPort() < 0)
    {
        perror("closeSerialPort");
        return -1;
    }

    printf("Connection closed!\n");

    return 0;
}
