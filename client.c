/*
client.c 
Author: Meryem El huseyin
Date: Nov 29, 2026
Usage: ./client <file_to_upload>
      (But should start the server first, and run both of them from the same directory)
1. Verifies that both well-known FIFOs exist (access()); exits if not.
2. Opens the source file with open() safe for binary.
3. Connects to the server and sends a FLAG_FILENAME packet.
4. Waits for the server's READY, then sends the file in BLOCK_SIZE FLAG_DATA packets. The last packet always has nbytes < BLOCK_SIZE
    maybe 0 if the file size is exact multiple of BLOCK_SIZE.
5. Closes the file, waits for "ALL DONE", prints ok, sends FLAG_DISCONNECT and exits.     


*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <signal.h>
#include "common.h"

// returns 1 if both FIFOs exist; otherwise reports which are missing.
static int fifos_present(void)
{
    int ok = 1;
    if(access(FIFO_S2C, F_OK) != 0){
        fprintf(stderr, "[client] FIFO '%s' (server -> client) is missing\n", FIFO_S2C);
        ok = 0;
    }
    if (!ok)
    fprintf(stderr, "[client] is the server even running? please start ./server first!\n");
    return ok;
}

// Build and send one packet. Returns 0 on success.
static int send_packet(int fd, char flag, const void *data, int nbytes)
{
    struct packet pkt;
    memset(&pkt, 0, sizeof(pkt));       // no stale bytes in the payload
    pkt.flag = flag;
    pkt.nbytes = nbytes;
    if (nbytes > 0)
    memcpy(pkt.payload, data, (size_t)nbytes);
  return (write_full(fd, &pkt, sizeof(pkt)) == sizeof(pkt)) ? 0 : -1;

}

// Wait for a status packet from the server; copies its text into msg.
static int recv_status(int fd, char *msg, size_t msglen)
{
    struct packet pkt;
    if (read_full(fd, &pkt, sezeof(pkt)) <= 0 || pkt.flag != FLAG_STATUS)
        return -1;
        pkt.payload[BLOCK_SIZE - 1] = '\0';
        strncpy(msg, pkt.payload, msglen - 1);
        msg[msglen - 1] = '\0';
        return 0;
}

// Read up to BLOCK_SIZE bytes from the source file (loop on short read)
static ssize_t read_block(int fd, char *buf)
{
    ssize_t done = 0;
    while (done < BLOCK_SIZE){
        ssize_t n = read(fd, buf + done, BLOCK_SIZE - done);
        if (n < 0) { if (errno == EINTR) continue; return -1;}
        if ( n == 0) break;   // end of file
        done += n;
    }
    return done;
}

int main(int argc, char *argv[])
{
    int srcfd, wr, rd;
    char buf[BLOCK_SIZE];
    char status[BLOCK_SIZE];
    long total = 0, blocks = 0;
    ssize_t n;

    // server gone -> write() fails with APIPE 
    signal(SIGPIPE, SIG_IGN);

    // 1. FIFOs must exist before we accept any input
    if(!fifos_present())
        return EXIT_FAILURE;
    
    if (argc != 2){
        fprintf(stderr, "Usage: %s <file_to_upload>\n", argv[0]);
        return EXIT_FAILURE;
    }    
    if(strlen(argv[1]) >= BLOCK_SIZE){
        fprintf(stderr, "[client] filename too long\n");
        return EXIT_FAILURE;
    }

// 2. open the source file (open/read only - binary safe)
srcfd = open(argv[1], O_RDONLY);
if (srcfd < 0){
    perror("[client] open source file");
    return EXIT_FAILURE;
}

// 3. connect: same order as the server (C2S then S2C)
printf("[client] Connecting to server ... \n");
wr = open(FIFO_C2S, O_WRONLY);
if (wr < 0){ 
    perror("[client] open C2S");
     close(srcfd); 
     return EXIT_FAILURE;
}
rd = open(FIFO_S2C, O_RDONLY);
if (rd < 0){
    perror("[client] open S2C");
    close(wr);
    close(srcfd);
    return EXIT_FAILURE;
}
printf("[client] Connected\n");

if (send_packet(wr, FLAG_FILENAME, argv[1], (int)strlen(argv[1]) + 1) < 0){
    perror("[client] send filename");
    goto fail;
}
printf("[client] sent filename %s \n", argv[1]);

if (recv_status(rd, status, sizeof(status)) < 0 || strcmp(status, "READY") != 0){
    fprintf(stderr, "[client] Server refused upload: %s \n", status);
    goto fail;
}

// 4. send the data. Loop ends after sending a short ( < BLOCK_SIZE) block.
do{
    n = read_block(srcfd, buf);
    if(n < 0) {
        perror("[client] read source file");
         goto fail;
    }
    if(send_packet(wr, FLAG_DATA, buf, (int)n) < 0){
        perror("[client] send data");
        goto fail;
    }
    total +=n;
    blocks++;
} while (n == BLOCK_SIZE);

close(srcfd);
srcfd = -1;
printf("[client] Sent %ld bytes in %ld packet(s); source file closed\n", total, blocks);

// 5. wait for the server's confirmation
if(recv_status(rd, status, sizeof(status)) < 0){
    fprintf(stderr, "[client] No confirmation from server\n");
    goto fail;
}
printf("[client] Server says: %s \n", status);
if(strcmp(status, "ALL DONE") == 0)
    printf("[client] OK - upload complete\n");
 
send_packet(wr, FLAG_DISCONNECT, NULL,0);
printf("[client] Disconnected\n");
close(wr);
close(rd);
return EXIT_SUCCESS;

fail: 
    if (srcfd >= 0) close(srcfd);
    close(wr);
    close(rd);
    return EXIT_FAILURE;
}