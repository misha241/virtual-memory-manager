# makefile for Virtual Memeory Unit (MMU)
#
# usage: make mmu 

CC=gcc
CFLAGS=-Wall

all: mmu

clean:
	rm -rf *.o
	rm -rf mmu
	
mmu: 
	$(CC) $(CFLAGS) -o mmu mmu.c 