#include <stdio.h>
#include <stdlib.h>
#include "alloc_list.h"
#include "ndc_internal.h"

int insertSorted(Map_entry** head, void* addr, size_t size) {
	Map_entry* newNode = (Map_entry*)malloc(sizeof(Map_entry));

    if (newNode == NULL) {
        return errno;
    }

	newNode->addr = addr;
	newNode->size = size;
	newNode->next = NULL;

	if (*head == NULL || (*head)->addr > addr) {
		newNode->next = *head;
		*head = newNode;
		return 0;
	}

	Map_entry* current = *head;
	while (current->next != NULL && current->next->addr < addr) {
		current = current->next;
	}

	newNode->next = current->next;
	current->next = newNode;

    return 0;
}

Map_entry* findEntryByAddr(Map_entry **head, void* addr) {
	Map_entry* current = *head;
	while (current != NULL) {
		if (current->addr == addr) {
			return current;
		}
		current = current->next;
	}
	return NULL;
}

int deleteEntryByAddr(Map_entry **head, void* addr) {
	Map_entry* current = *head;
	Map_entry* prev = NULL;

	while (current != NULL) {
		if (current->addr == addr) {
			if (prev == NULL) {
				*head = current->next;
			} else {
				prev->next = current->next;
			}
			free(current);
			return 0;
		}
		prev = current;
		current = current->next;
	}
	return ENXIO;
}

void printList(Map_entry** head) {
	Map_entry* temp = *head;
	while (temp != NULL) {
		ndcDebug("[%s:%d] [addr: %p, size: %lu] ->\n", __func__, __LINE__, temp->addr, temp->size);
		temp = temp->next;
	}
}

void freeList(Map_entry** head) {
	Map_entry* temp;
	while (*head != NULL) {
		temp = *head;
		*head = (*head)->next;
		free(temp);
	}
}
