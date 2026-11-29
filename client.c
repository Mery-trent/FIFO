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
