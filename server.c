/*
server.c
Author: Meryem Elhuseyin
Date: Nov 29, 2026
Usage: ./server         (start this first, in its own terminal)

1. Makes sure both well-known FIFOs exist (creates any that are missing)
2. Waits for a client to connect (open the FIFOs)
3. Receives a FLAG_FILENAME packet, opens <basename>_local_clone for output
4. Recieves FLAG_DATA packets and writes nbytes of each to the clone
    A packet with nbytes < BLOCK_SIZE in the last block of the file.
5. Closes the clone and sends "All DONE" to the client 
6. Waits for the client's FLAG_DISCONNECT, then goes back to step 2

** Stop the server with CTRL-C or kill -INT <pid>; the signal handler closes everything and removes the FIFOs
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <libgen.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <signal.h>
#include "common.h"

static volatile sig_atomic_t keep_running = 1; 

//=====================================
//      signal handling
//======================================
 
static void handle_signal(int sig)
{
    (void)sig;
    keep_running = 0;      // main loop notices and shuts down cleanly

}

static void install_signal_handlers(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;        // no sa_restart: blocking open()/read() return EINTR
    
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);   // client vanished -> write() returns EPIPE instead

}

//--------------FIFO setup--------------------
// Create the fifo 'name' if it does not already exist. returns 0 on success

static int ensure_fifo(const char *name)
{
    if (access(name, F_OK) == 0) {
        printf("[server] FIFO '%s' already exists\n", name);
        return 0;
    }
    if (mkfifo(name, 0600) < 0){
       perror("[server] mkfifo");
       return -1;
    }
    printf("[server] Created FIFO '%s' \n", name);
    return 0;
}

// send a status string to the client
static int send_status(int fd, const char *msg)
{
    struct packet pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.flag = FLAG_STATUS;
    pkt.nbytes = (int)strlen(msg) + 1;
    strncpy(pkt.payload, msg, BLOCK_SIZE - 1);
    return (write_full(fd, &pkt, sizeof(pkt)) == sizeof(pkt)) ? 0 : -1;

}

/*
* Build the output name: basename of what the client sent + CLONE_SUFFIX.
  Using only the basename means the clone is written in the server's directory
  and never overwrites the client's source file

*/
static void build_output_name(const char *client_name, char *out, size_t outlen)
{
    char tmp[BLOCK_SIZE];
    strncpy(tmp, client_name, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';
    snprintf(out, outlen, "%s%s", basename(tmp), CLONE_SUFFIX);
}

/*
Recieve one file from an already-connected client
Returns 0 if the client finished normally, -1 if the session broke.
*/
static int handle_client(int rd, int wr)
{
    struct packet pkt;
    char outname[BLOCK_SIZE + sizeof(CLONE_SUFFIX)];
    int outfd;
    long total = 0, blocks = 0;
    ssize_t r;

    // 1. filename packet
    r = read_full(rd, &pkt, sizeof(pkt));
    if(r <= 0){
        fprintf(stderr, "[server] Client hung up before sending a filename\n"); 
        return -1;

    }
    if(pkt.flag != FLAG_FILENAME || pkt.nbytes <= 0 || pkt.nbytes > BLOCK_SIZE)
    {
        fprintf(stderr, "[server] Expexted a filename packet, got flag '%c'\n", pkt.flag);
        send_status(wr, "ERROR: expected filename");
        return -1;
    }
    pkt.payload[BLOCK_SIZE - 1] = '\0';
    printf("[server] Client is uploading '%s' \n", pkt.payload);

    build_output_name(pkt.payload, outname, sizeof(outname));
    outfd = open(outname, O_WRONLY | O_CREAT | O_TRUNC, 0644);
   
    if(outfd < 0){
        perror("[server] open output file");
        send_status(wr, "ERROR: server cannot create output file");
        return -1;
    }
    printf("[server] Writing to '%s' \n", outname);
    send_status(wr, "READY");       // tell client to start


    // 2. data packets
    for(;;){
        r = read_full(rd, &pkt, sizeof(pkt));
        if(r <= 0){
            fprintf(stderr, "[server] Connection lost during transfer\n");
            close(outfd);
            return -1;
        }
        if (pkt.flag != FLAG_DATA || pkt.nbytes < 0 || pkt.nbytes > BLOCK_SIZE){

            fprintf(stderr, "[server] Bad data packet (flag '%c', nbytes %d )\n", pkt.flag, pkt.nbytes);
            close(outfd);
            return -1;
        }
               if (pkt.nbytes > 0 && write_full(outfd, pkt.payload, (size_t)pkt.nbytes) != pkt.nbytes) {
            perror("[server] write output file");
            close(outfd);
            return -1;
        }

         total += pkt.nbytes;
        blocks++;
        if (pkt.nbytes < BLOCK_SIZE)                /* short block == end of file */
            break;
    
    close(outfd);
    printf("[server] Received %ld bytes in %ld packet(s); '%s' closed\n",
           total, blocks, outname);
    }
    // 3. done message
    send_status(wr, "ALL DONE");
    
    // 4. wait for the disconnect
    r = read_full(rd, &pkt, sizeof(pkt));
    if(r > 0 && pkt.flag == FLAG_DISCONNECT)
        printf("[server] Client disconnected\n");
    else 
        printf("[server] Client closed the channel without a disconnect message \n");
      return 0;

}

// the beginning of main
int main(void)
{
    install_signal_handlers();

    if(ensure_fifo(FIFO_C2S) < 0 || ensure_fifo(FIFO_S2C) < 0)
        return EXIT_FAILURE;
    
    printf("[server] PID %d - press CTRL-C to stop\n", (int)getpid());
    
    while(keep_running){
        int rd, wr;
        printf("[server] Waiting for a client ...");
        fflish(stdout);

        // Same open order as the client (C2S then S2C) to avoid deadlock.
        // Each open() blocks until the other end is opened
        rd = open(FIFO_C2S, O_RDONLY);
        if(rd < 0)
        {
            if(errno == EINTR)
               break;
          perror("[server] open C2S");
          break;     
        }

        wr = open(FIFO_S2C, O_WRONLY);
        if(wr < 0){
            close(rd);
            if(errno == EINTR) break;
            perror("[server] open S2C");
            break;
        }

        printf("[server] Client connected \n");
        handle_client(rd, wr);

        close(rd);
        close(wr);
    }
    printf("\n[server] Shutting down, removing FIFOs\n");
    unlink(FIFO_C2S);
    unlink(FIFO_S2C);
    return EXIT_SUCCESS;
}
