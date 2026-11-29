/*
common.h
Definitions shared by serner.c and client.c 
By: Meryem El Huseyin
Date: Nov 29, 2026
*/
#ifndef COMMON_H
#define COMMON_H

#include <unistd.h>
#include <errno.h>

/* well-known FFIFO name created in the directory where the server is started in 
Run the client from the same directory */

#define FIFO_C2S "client_to_server_fifo"
#define FIFO_S2C "server_to_client_fifo"

#define BLOCK_SIZE 1024       // fixed payload size

#define CLONE_SUFFIX "local_clone"   //append to the uploaded file's name

// Packet types ("flag" field)
#define FLAG_FILENAME 'f'    //payload holds the file name
#define FLAG_DATA 'd'        //payload holds raw file pytes
#define FLAG_DISCONNECT 'x'  //client is hanging up 
#define FLAG_STATUS  's'     //server to client status message

// every message on the channel is either one of the following
struct packet 
{
    int nbytes;     //number of valid bytes in payload
    char flag;      // one of the FLAG values 
    char payload [BLOCK_SIZE];   // raw bytes being transferred
};
