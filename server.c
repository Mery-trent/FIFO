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

