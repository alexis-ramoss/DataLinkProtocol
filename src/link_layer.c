// RCOM 2026/2027
//
// Link layer protocol implementation

#include "link_layer.h"
#include "serial_port.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

// MISC
#define _POSIX_SOURCE 1 // POSIX compliant source
#define BUF_SIZE 256

#define FLAG 0x7E
#define ESC 0x7D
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
#define UA_STATE_I_FRAME 6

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

// Worst case: header (4) + stuffed payload and BCC2 + final flag
#define MAX_FRAME_SIZE (2 * (MAX_PAYLOAD_SIZE + 1) + 6)

int alarmEnabled = FALSE;
int alarmCount = 0;

int txNs = 0; // Ns of the next I frame to send
int rxNs = 0; // Ns of the next I frame expected

int timeoutSec = 3;          // Retransmission timeout (from LinkLayer.timeout)
int maxRetries = MAX_TRIES;  // Maximum number of retransmissions (from LinkLayer.nRetransmissions)

// Transmission statistics
int statFramesSent = 0;      // I frames sent (without retransmissions)
int statRetransmissions = 0; // I frames retransmitted (timeout or REJ)
int statTimeouts = 0;
int statRejReceived = 0;
int statFramesReceived = 0;  // I frames accepted
int statDuplicates = 0;
int statRejSent = 0;
long statBytesSent = 0;      // Payload bytes sent
long statBytesReceived = 0;  // Payload bytes received
time_t statStartTime = 0;

// Alarm function handler.
// This function will run whenever the signal SIGALRM is received.
void alarmHandler(int signal)
{
    alarmEnabled = FALSE;
    alarmCount++;

    printf("Alarm #%d received\n", alarmCount);
}

static void initLink(LinkLayer llParameters)
{
    if (llParameters.timeout > 0) timeoutSec = llParameters.timeout;
    if (llParameters.nRetransmissions > 0) maxRetries = llParameters.nRetransmissions;

    statFramesSent = statRetransmissions = statTimeouts = statRejReceived = 0;
    statFramesReceived = statDuplicates = statRejSent = 0;
    statBytesSent = statBytesReceived = 0;
    statStartTime = time(NULL);
}

static void printStatistics()
{
    printf("\n---- Transmission statistics ----\n");
    printf("I frames sent: %d (%ld payload bytes)\n", statFramesSent, statBytesSent);
    printf("I frames retransmitted: %d (timeouts: %d, REJ received: %d)\n",
           statRetransmissions, statTimeouts, statRejReceived);
    printf("I frames accepted: %d (%ld payload bytes)\n", statFramesReceived, statBytesReceived);
    printf("Duplicate I frames received: %d\n", statDuplicates);
    printf("REJ sent: %d\n", statRejSent);
    printf("Elapsed time: %ld s\n", (long)(time(NULL) - statStartTime));
    printf("---------------------------------\n\n");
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

    initLink(llParameters);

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

    alarmCount = 0;
    alarmEnabled = FALSE;

    int flag = UA_STATE_START;

    while (flag != UA_STATE_STOP && alarmCount <= maxRetries)
    {
        if (alarmEnabled == FALSE)
        {
            bytes = writeBytesSerialPort(establish_bytes, 5);
            printf("Establishment bytes written to serial port\n");

            alarm(timeoutSec); // Set alarm to be triggered in 3s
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
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
            else flag = UA_STATE_START;
            break;

            case UA_STATE_A :
            if (byte == C_UA) {
                    flag = UA_STATE_C_RCV;
                }
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
            else flag = UA_STATE_START;
            break;

            case UA_STATE_C_RCV :
            if (byte == (A_SENDER^C_UA)) {
                    flag = UA_STATE_BCC;
                }
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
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

    if (flag != UA_STATE_STOP)
    {
        alarm(0);
        printf("Connection failed: no UA received\n");
        closeSerialPort();
        return -1;
    }

    txNs = 0;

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

    initLink(llParameters);

    // Connection establishment
    int flag = UA_STATE_START;

    unsigned char byte;

    while (flag != UA_STATE_STOP) {
        switch(flag) {
            case UA_STATE_START :
            if (readByteSerialPort(&byte) <= 0) continue;
            if (byte == FLAG) {
                    flag = UA_STATE_FLAG_RCV;
                }
            printf("start");
            break;

            case UA_STATE_FLAG_RCV :
            if (readByteSerialPort(&byte) <= 0) continue;
            if (byte == A_SENDER) {
                    flag = UA_STATE_A;
                }
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
            else flag = UA_STATE_START;
            break;

            case UA_STATE_A :
            if (readByteSerialPort(&byte) <= 0) continue;
            if (byte == C_SET) {
                    flag = UA_STATE_C_RCV;
                }
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
            else flag = UA_STATE_START;
            break;

            case UA_STATE_C_RCV :
            if (readByteSerialPort(&byte) <= 0) continue;
            if (byte == (A_SENDER^C_SET)) {
                    flag = UA_STATE_BCC;
                }
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
            else flag = UA_STATE_START;
            break;

            case UA_STATE_BCC :
            if (readByteSerialPort(&byte) <= 0) continue;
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
    
    if (bytes < 0)
    {
        perror("writeBytesSerialPort");
        return -1;
    }
    printf("Establishment bytes written to serial port\n");

    rxNs = 0;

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
// Appends byte to frame (at position *len), applying byte stuffing
static void stuffByte(unsigned char *frame, int *len, unsigned char byte)
{
    if (byte == FLAG || byte == ESC)
    {
        frame[(*len)++] = ESC;
        frame[(*len)++] = byte ^ 0x20;
    }
    else frame[(*len)++] = byte;
}

int llSend(const unsigned char *buf, int bufSize)
{
    if (bufSize < 0 || bufSize > MAX_PAYLOAD_SIZE) return -1;

    unsigned char packet[MAX_FRAME_SIZE] = {0};

    unsigned char bcc2 = 0;
    int bytes = 0;
    int len = 0;

    //keep track of which Info frame is currently to be written
    int currI = txNs;

    //build frame
    packet[len++] = FLAG;
    packet[len++] = A_SENDER;
    if (currI == 0) packet[len++] = C_I0;
    else packet[len++] = C_I1;
    packet[len++] = A_SENDER ^ packet[2];

    for (int i = 0; i < bufSize; i++)
    {
        stuffByte(packet, &len, buf[i]);
        bcc2 ^= buf[i];
    }

    stuffByte(packet, &len, bcc2);
    packet[len++] = FLAG;

    bytes += writeBytesSerialPort(packet, len);
    statFramesSent++;
    statBytesSent += bufSize;
    printf("I frame (Ns=%d) written to serial port\n", currI);

    //read response
    struct sigaction act = {0};
    act.sa_handler = &alarmHandler;
    sigaction(SIGALRM, &act, NULL);

    int accepted = FALSE;
    int tries = 0;
    int success = FALSE;
    int flag = R_STATE_START;
    unsigned char byte;
    unsigned char expectedRR = (currI == 0) ? C_RR1 : C_RR0;
    unsigned char rej = (currI == 0) ? C_REJ0 : C_REJ1;

    alarmCount = 0;
    alarm(timeoutSec);
    alarmEnabled = TRUE;

    while (success == FALSE)
    {
        if (alarmEnabled == FALSE)
        {
            if (tries++ >= maxRetries)
            {
                alarm(0);
                return -1;
            }
            bytes += writeBytesSerialPort(packet, len);
            statTimeouts++;
            statRetransmissions++;
            printf("I frame (Ns=%d) retransmitted after timeout\n", currI);
            flag = R_STATE_START;
            alarm(timeoutSec);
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

        if (flag == R_STATE_STOP)
        {
            if (accepted == TRUE)
            {
                printf("RR received for I frame (Ns=%d)\n", currI);
                success = TRUE;
            }
            else
            {
                statRejReceived++;
                statRetransmissions++;
                printf("REJ received for I frame (Ns=%d)\n", currI);
                if (tries >= maxRetries)
                {
                    alarm(0);
                    return -1;
                }
                alarm(0);
                bytes += writeBytesSerialPort(packet, len);
                tries++;
                flag = R_STATE_START;
                alarm(timeoutSec);
                alarmEnabled = TRUE;
            }
        }
    }

    alarm(0);
    txNs ^= 1;

    return bytes;
}

////////////////////////////////////////////////
// LLRECEIVE
////////////////////////////////////////////////

// Sends a supervision frame (RR, REJ or UA) as a reply of the receiver
static void sendResponse(unsigned char c)
{
    unsigned char response[5];

    response[0] = FLAG;
    response[1] = A_SENDER;
    response[2] = c;
    response[3] = A_SENDER ^ c;
    response[4] = FLAG;

    writeBytesSerialPort(response, 5);
}

int llReceive(unsigned char *packet)
{
    int bytes = 0;
    unsigned char byte;

    int flag = I_STATE_START;

    unsigned char data[MAX_PAYLOAD_SIZE + 1]; // destuffed data followed by BCC2
    int dataLen = 0;
    int escaped = FALSE;

    unsigned char c = 0;
    unsigned char bcc2;
    int currI;

    while (TRUE)
    {
        bytes = readByteSerialPort(&byte);
        if (bytes < 0 && errno != EINTR) return -1;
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
            else if (byte != FLAG) flag = I_STATE_START;
            break;

            case I_STATE_A :
                if (byte == C_I0 || byte == C_I1 || byte == C_SET)
                {
                    c = byte;
                    flag = I_STATE_C_RCV;
                }
                else if (byte == FLAG) flag = I_STATE_FLAG_RCV;
                else flag = I_STATE_START;
                break;

            case I_STATE_C_RCV :
                if (byte == (A_SENDER ^ c))
                {
                    dataLen = 0;
                    escaped = FALSE;
                    flag = I_STATE_DATA;
                }
                else if (byte == FLAG) flag = I_STATE_FLAG_RCV;
                else flag = I_STATE_START;
                break;

            case I_STATE_DATA :
                if (byte == FLAG)
                {
                    // end of frame (this flag may also open the next one)
                    flag = I_STATE_FLAG_RCV;

                    if (c == C_SET)
                    {
                        // SET repeated because our UA was lost
                        printf("SET received again, UA sent\n");
                        sendResponse(C_UA);
                    }
                    else if (dataLen >= 1)
                    {
                        currI = (c == C_I0) ? 0 : 1;

                        bcc2 = 0;
                        for (int i = 0; i < dataLen - 1; i++) bcc2 ^= data[i];

                        if (currI != rxNs)
                        {
                            // duplicate: discard data but confirm it
                            statDuplicates++;
                            printf("Duplicate I frame (Ns=%d), RR sent\n", currI);
                            sendResponse(rxNs == 0 ? C_RR0 : C_RR1);
                        }
                        else if (bcc2 == data[dataLen - 1])
                        {
                            statFramesReceived++;
                            statBytesReceived += dataLen - 1;
                            printf("I frame (Ns=%d) accepted\n", currI);
                            memcpy(packet, data, dataLen - 1);
                            rxNs ^= 1;
                            sendResponse(rxNs == 0 ? C_RR0 : C_RR1);
                            return dataLen - 1;
                        }
                        else
                        {
                            statRejSent++;
                            printf("BCC2 error on I frame (Ns=%d), REJ sent\n", currI);
                            sendResponse(currI == 0 ? C_REJ0 : C_REJ1);
                        }
                    }
                }
                else
                {
                    if (escaped)
                    {
                        byte ^= 0x20;
                        escaped = FALSE;
                    }
                    else if (byte == ESC)
                    {
                        escaped = TRUE;
                        break;
                    }

                    if (dataLen > MAX_PAYLOAD_SIZE) flag = I_STATE_START; // too long, discard frame
                    else data[dataLen++] = byte;
                }
                break;
        }
    }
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
    alarmEnabled = FALSE;

    int flag = UA_STATE_START;

    while (flag != UA_STATE_STOP && alarmCount <= maxRetries)
    {
        if (alarmEnabled == FALSE)
        {
            bytes = writeBytesSerialPort(closing_bytes, 5);
            printf("Disconnect bytes written to serial port\n");

            alarm(timeoutSec); // Set alarm to be triggered in 3s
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
            if (byte == A_RECEIVER) {
                    flag = UA_STATE_A;
                }
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
            else flag = UA_STATE_START;
            break;

            case UA_STATE_A :
            if (byte == C_DISC) {
                    flag = UA_STATE_C_RCV;
                }
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
            else flag = UA_STATE_START;
            break;

            case UA_STATE_C_RCV :
            if (byte == (A_RECEIVER^C_DISC)) {
                    flag = UA_STATE_BCC;
                }
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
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

    if (flag != UA_STATE_STOP)
    {
        alarm(0);
        printf("Connection closing failed: no DISC received\n");
        closeSerialPort();
        return -1;
    }

    closing_bytes[1] = A_RECEIVER;
    closing_bytes[2] = C_UA;
    closing_bytes[3] = A_RECEIVER ^ C_UA;
    
    bytes = writeBytesSerialPort(closing_bytes, 5);
    printf("UA bytes written to serial port\n");

    printStatistics();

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

    int flag = UA_STATE_START;

    while (flag != UA_STATE_STOP)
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
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
            else flag = UA_STATE_START;
            break;

            case UA_STATE_A :
            if (byte == C_DISC) {
                    flag = UA_STATE_C_RCV;
                }
            else if (byte == C_I0 || byte == C_I1) {
                    flag = UA_STATE_I_FRAME;
                }
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
            else flag = UA_STATE_START;
            break;

            case UA_STATE_I_FRAME :
            if (byte == FLAG) {
                    statDuplicates++;
                    printf("Repeated I frame while closing, RR sent\n");
                    sendResponse(rxNs == 0 ? C_RR0 : C_RR1);
                    flag = UA_STATE_FLAG_RCV;
                }
            break;

            case UA_STATE_C_RCV :
            if (byte == (A_SENDER^C_DISC)) {
                    flag = UA_STATE_BCC;
                }
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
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
    unsigned char closing_bytes[5];

    closing_bytes[0] = closing_bytes[4] = FLAG;
    closing_bytes[1] = A_RECEIVER;
    closing_bytes[2] = C_DISC;
    closing_bytes[3] = A_RECEIVER ^ C_DISC;

    flag = UA_STATE_START;
    alarmCount = 0;
    alarmEnabled = FALSE;

    // Send DISC and wait for the UA of the transmitter
    while(flag != UA_STATE_STOP && alarmCount <= maxRetries){
        if (alarmEnabled == FALSE)
        {
            bytes = writeBytesSerialPort(closing_bytes, 5);
            printf("Disconnect bytes written to serial port\n");

            alarm(timeoutSec); // Set alarm to be triggered in 3s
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
            if (byte == A_RECEIVER) {
                    flag = UA_STATE_A;
                }
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
            else flag = UA_STATE_START;
            break;

            case UA_STATE_A :
            if (byte == C_UA) {
                    flag = UA_STATE_C_RCV;
                }
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
            else flag = UA_STATE_START;
            break;

            case UA_STATE_C_RCV :
            if (byte == (A_RECEIVER^C_UA)) {
                    flag = UA_STATE_BCC;
                }
            else if (byte == FLAG) flag = UA_STATE_FLAG_RCV;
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

    alarm(0);

    printStatistics();

    // Close serial port
    if (closeSerialPort() < 0)
    {
        perror("closeSerialPort");
        return -1;
    }

    if (flag != UA_STATE_STOP)
    {
        printf("Connection closed without UA from the transmitter\n");
        return -1;
    }

    printf("Connection closed!\n");

    return 0;
}
