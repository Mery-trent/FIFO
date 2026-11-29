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


/*
* read full/ write full
* keep calling read()/write() until exactly 'len' bytes are moved the last call may move fewer
* returns len on success, 0 if EOF is hit before any bytes was read, -1 on error or on a short read at EOF

*/
static inline ssize_t read_full(int fd, void *buf, size_t len){
    size_t done = 0;
    while (done < len){
    
    size_t n = read(fd, (char *)buf + done, len - done);
     if(n < 0){
        if(errno == EINTR) continue;
        return -1;
     }
     else if(n == 0)
         {
          // EOF is launched
          return (done == 0) ? 0 : -1;
         }
         done += (size_t)n;
    }
    return (ssize_t)done;
}
static inline ssize_t write_full(int fd, const void *buf, size_t len)
{
    size_t done = 0;
    while (done < len){
        ssize_t n = write(fd, (const char *)buf + done, len - done);
        if (n < 0){
            if(errno == EINTR) continue;
            return -1;
        }
        done += (size_t)n;
    }
    return (ssize_t)done;
} 
#endif