#include <stdio.h>
#include <stdlib.h>

typedef struct Map_entry {
	void* addr;
	size_t size;
	struct Map_entry* next;
} Map_entry;

int insertSorted(Map_entry** head, void *addr, size_t size);

Map_entry* findEntryByAddr(Map_entry **head, void* addr);

int deleteEntryByAddr(Map_entry **head, void* addr);

void printList(Map_entry** head);

void freeList(Map_entry** head);
