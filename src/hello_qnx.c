
#include <stdio.h>
#include <stdlib.h>
#include <sys/neutrino.h>
#include <unistd.h>

int main(void)
{
    printf("=================================\n");
    printf(" HANZO SDV | QNX Application Test\n");
    printf("=================================\n");

    printf("Operating system: QNX Neutrino\n");
    printf("Process ID: %d\n", getpid());
    printf("Process running successfully.\n");

    return EXIT_SUCCESS;
}
