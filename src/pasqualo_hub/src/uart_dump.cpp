#include <unistd.h>
#include <cstring>
#include <cstdio>

#include <cerrno>
#include <fcntl.h>

int main() {
    int fd = open("/dev/ttyAMA0", O_RDWR);
    if( fd == -1){
        printf("ERROR: %s\n", strerror(errno));
    } else{
        printf("UART port opened\n");
        return -1;
    }
    

    close(fd);
    return 0; 
}

