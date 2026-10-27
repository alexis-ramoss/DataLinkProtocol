// RCOM 2026/2027
//
// Application layer protocol implementation

#include "application_layer.h"
#include "link_layer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define C_DATA 2
#define C_START 1
#define C_END 3

#define T_SIZE 0
#define T_NAME 1

// Data packet header: C, L2, L1
#define DATA_HEADER_SIZE 3

// Builds a control packet (START or END) with the file size and name.
// Returns the packet size.
static int buildControlPacket(unsigned char *packet, unsigned char control,
                              long fileSize, const char *fileName)
{
    int n = 0;

    packet[n++] = control;

    // File size, big-endian, using the minimum number of octets
    int sizeBytes = 1;
    for (long s = fileSize >> 8; s > 0; s >>= 8) sizeBytes++;

    packet[n++] = T_SIZE;
    packet[n++] = sizeBytes;
    for (int i = sizeBytes - 1; i >= 0; i--) packet[n++] = (fileSize >> (8 * i)) & 0xFF;

    int nameLen = strlen(fileName);
    if (nameLen > 255) nameLen = 255;

    packet[n++] = T_NAME;
    packet[n++] = nameLen;
    memcpy(packet + n, fileName, nameLen);
    n += nameLen;

    return n;
}

// Reads the file size from a control packet. Returns -1 if it is not there.
static long parseControlPacketSize(const unsigned char *packet, int packetSize)
{
    int i = 1;

    while (i + 2 <= packetSize)
    {
        unsigned char t = packet[i];
        unsigned char l = packet[i + 1];

        if (i + 2 + l > packetSize) return -1;

        if (t == T_SIZE)
        {
            long size = 0;
            for (int k = 0; k < l; k++) size = (size << 8) | packet[i + 2 + k];
            return size;
        }

        i += 2 + l;
    }

    return -1;
}

// Size of the file fragment placed in each DATA packet (and therefore the
// size of each I frame). Can be reduced with the FRAGMENT_SIZE environment 
// variable, which is used in the protocol efficiency study.
static int getFragmentSize()
{
    int fragmentSize = MAX_PAYLOAD_SIZE - DATA_HEADER_SIZE;

    const char *env = getenv("FRAGMENT_SIZE");
    if (env != NULL && atoi(env) > 0 && atoi(env) < fragmentSize)
    {
        fragmentSize = atoi(env);
    }

    return fragmentSize;
}

static double elapsedSeconds(const struct timespec *start, const struct timespec *end)
{
    return (end->tv_sec - start->tv_sec) + (end->tv_nsec - start->tv_nsec) / 1e9;
}

static int sendFile(const char *filename, int baudRate)
{
    FILE *file = fopen(filename, "rb");
    if (file == NULL)
    {
        perror("fopen");
        return -1;
    }

    fseek(file, 0, SEEK_END);
    long fileSize = ftell(file);
    fseek(file, 0, SEEK_SET);

    unsigned char packet[MAX_PAYLOAD_SIZE];
    int packetSize;

    int fragmentSize = getFragmentSize();
    struct timespec startTime, endTime;
    clock_gettime(CLOCK_MONOTONIC, &startTime);

    packetSize = buildControlPacket(packet, C_START, fileSize, filename);
    if (llSend(packet, packetSize) < 0)
    {
        printf("Error sending START packet\n");
        fclose(file);
        return -1;
    }
    printf("START packet sent (file size: %ld bytes)\n", fileSize);

    // DATA packets
    unsigned char fragment[MAX_PAYLOAD_SIZE - DATA_HEADER_SIZE];
    long totalSent = 0;
    size_t bytesRead;

    while ((bytesRead = fread(fragment, 1, fragmentSize, file)) > 0)
    {
        packet[0] = C_DATA;
        packet[1] = bytesRead / 256; // L2
        packet[2] = bytesRead % 256; // L1
        memcpy(packet + DATA_HEADER_SIZE, fragment, bytesRead);

        if (llSend(packet, DATA_HEADER_SIZE + bytesRead) < 0)
        {
            printf("Error sending DATA packet\n");
            fclose(file);
            return -1;
        }

        totalSent += bytesRead;
        printf("DATA packet sent (%ld/%ld bytes)\n", totalSent, fileSize);
    }

    fclose(file);

    // END packet
    packetSize = buildControlPacket(packet, C_END, fileSize, filename);
    if (llSend(packet, packetSize) < 0)
    {
        printf("Error sending END packet\n");
        return -1;
    }
    printf("END packet sent\n");

    // Protocol efficiency: S = R / C, where R is the received bitrate
    // (file bits / transfer time) and C the link capacity (baud rate)
    clock_gettime(CLOCK_MONOTONIC, &endTime);
    double transferTime = elapsedSeconds(&startTime, &endTime);
    double R = fileSize * 8 / transferTime;
    printf("EFFICIENCY file_bytes=%ld fragment=%d C=%d time=%.4f R=%.1f S=%.5f\n",
           fileSize, fragmentSize, baudRate, transferTime, R, R / baudRate);

    return 0;
}

static int receiveFile(const char *filename)
{
    FILE *file = NULL;
    unsigned char packet[MAX_PAYLOAD_SIZE];
    long expectedSize = -1;
    long totalReceived = 0;
    int finished = FALSE;

    while (!finished)
    {
        int n = llReceive(packet);
        if (n < 0)
        {
            printf("Error receiving packet\n");
            if (file != NULL) fclose(file);
            return -1;
        }
        if (n == 0) continue;

        switch (packet[0])
        {
            case C_START:
                if (file != NULL) break; // START already received
                expectedSize = parseControlPacketSize(packet, n);
                file = fopen(filename, "wb");
                if (file == NULL)
                {
                    perror("fopen");
                    return -1;
                }
                printf("START packet received (file size: %ld bytes)\n", expectedSize);
                break;

            case C_DATA:
            {
                if (file == NULL || n < DATA_HEADER_SIZE)
                {
                    printf("Unexpected DATA packet\n");
                    if (file != NULL) fclose(file);
                    return -1;
                }

                int k = 256 * packet[1] + packet[2];
                if (k != n - DATA_HEADER_SIZE)
                {
                    printf("DATA packet with wrong size (L2L1=%d, received=%d)\n",
                           k, n - DATA_HEADER_SIZE);
                    fclose(file);
                    return -1;
                }

                fwrite(packet + DATA_HEADER_SIZE, 1, k, file);
                totalReceived += k;
                printf("DATA packet received (%ld/%ld bytes)\n", totalReceived, expectedSize);
                break;
            }

            case C_END:
                finished = TRUE;
                printf("END packet received\n");
                break;

            default:
                printf("Unknown packet type %d ignored\n", packet[0]);
                break;
        }
    }

    if (file == NULL)
    {
        printf("END packet received before START packet\n");
        return -1;
    }

    fclose(file);

    if (expectedSize >= 0 && totalReceived != expectedSize)
    {
        printf("File size mismatch: expected %ld bytes, received %ld\n",
               expectedSize, totalReceived);
        return -1;
    }

    return 0;
}

void applicationLayer(const char *serialPort, const char *role, int baudRate,
                      int nTries, int timeout, const char *filename)
{
    LinkLayer llParameters = {
        .baudRate = baudRate,
        .nRetransmissions = nTries,
        .timeout = timeout,
    };
    strcpy(llParameters.serialPort, serialPort);

    if (strcmp(role, "tx") == 0)
    {
        if (llOpenTx(llParameters) < 0)
        {
            printf("Error opening the connection\n");
            return;
        }

        if (sendFile(filename, baudRate) < 0)
        {
            printf("File transfer failed\n");
            return;
        }

        llCloseTx();
    }
    else if (strcmp(role, "rx") == 0)
    {
        if (llOpenRx(llParameters) < 0)
        {
            printf("Error opening the connection\n");
            return;
        }

        if (receiveFile(filename) < 0)
        {
            printf("File transfer failed\n");
            return;
        }

        llCloseRx();
    }
    else
    {
        printf("Invalid role: %s. Must be 'tx' or 'rx'.\n", role);
        return;
    }
}
