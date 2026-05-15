#ifndef NDC_API_CXL_MEM_H
#define NDC_API_CXL_MEM_H

#define CXL_MEM_PATH                            "/dev/dax"
#define CXL_MEM_BASE                            0x0
#define CXL_MEM_OFFSET                          0X0
#define CXL_MEM_ADDR                            (CXL_MEM_BASE + CXL_MEM_OFFSET)    // CXL Memory Address
#define CXL_MEM_QUEUE_SIZE                      0x200000        // 2MB

#define NDC_REQ_QUEUE_SIZE                      8
#define NDC_RESP_QUEUE_SIZE                     8
#define NDC_MAX_KERNEL_SLOT_COUNT               4
#define NDC_CPU_UTIL_REGISTER_OFFSET            0x28
#define NDC_REQUEST_QUEUE_HEAD                  0x68

/* Pre-defined Opcode */
// Opcode
#define NDC_OP_LOAD_KERNEL                      0x01
#define NDC_OP_UNLOAD_KERNEL                    0x02
#define NDC_OP_ACTIVATE_KERNEL                  0x03
#define NDC_OP_DEACTIVATE_KERNEL                0x04
#define NDC_OP_EXECUTE_KERNEL                   0x05
#define NDC_OP_RETRIEVE_EXECUTION_RESULT        0x06

// Command Status Code
#define STATUS_SUCCESS                      0x0
#define STATUS_TOO_BIG_BINARY_SIZE          0x1
#define STATUS_SLOT_IS_OCCUPIED             0x2
#define STATUS_SLOT_IS_EMPTY                0x3
#define STATUS_KERNEL_IS_NOT_ACTIVATED      0x4
#define STATUS_INVALID_ARGUMENT             0x5
#define STATUS_KERNEL_IS_ALREADY_ACTIVATED  0x6
#define STATUS_EXECUTION_FAILURE            0x7

typedef struct NDC_Cap {
    volatile uint16_t resp_q_size;
    volatile uint16_t req_q_size;
    volatile uint32_t max_kernel_slot : 4;
    volatile uint32_t rsvd1 : 28;
    volatile uint64_t rsvd2;
    volatile uint64_t stored_kernel_offset;  // = c1
    volatile uint64_t req_q_offset;          // = c2
    volatile uint64_t resp_q_offset;         // = c3
} NDC_Cap;

typedef struct Queue_Info {
    volatile uint16_t req_q_head;
    volatile uint16_t req_q_tail;
    volatile uint16_t resp_q_head;
    volatile uint16_t resp_q_tail;
} Queue_Info;

typedef struct Kernel_Slot {
    volatile uint16_t slot_idx : 4;
    volatile uint16_t occupied : 1;
    volatile uint16_t activated : 1;
    volatile uint16_t rsvd1 : 10;
    volatile uint16_t rsvd2;
    volatile uint32_t program_size;
    volatile uint64_t program_identifier;
} Kernel_Slot;

typedef struct Req_Queue {
    volatile uint16_t identifier;
    volatile uint8_t opcode;
    volatile uint8_t rsvd1;
    volatile uint32_t rsvd2;
    union {
        volatile uint64_t field1;
        struct {
            volatile uint8_t slot_idx : 4;
            volatile uint8_t rsvd1 : 4;
            volatile uint16_t rsvd2;
            volatile uint32_t kernel_size;
        } load1;
        struct {
            volatile uint8_t slot_idx : 4;
        } unload;
        struct {
            volatile uint8_t slot_idx : 4;
        } activate;
        struct {
            volatile uint8_t slot_idx : 4;
        } deactivate;
        struct {    // TODO
            volatile uint8_t slot_idx : 4;
        } execute;
    };  // field1
    union {
        volatile uint64_t field2;
        struct {
            volatile uint32_t num_of_bytes;          // [95:64]
            volatile uint32_t load_offset;           // [127:96]
        } load2;
    };
    union {
        volatile uint64_t field3;
        struct {
            volatile uint64_t program_identifier;    // [191:128]
        } load3;
    };
    volatile uint64_t baddr1, baddr2;    // [383:256] -> 32 * 4
} Req_Queue;

typedef struct Resp_Queue {
    volatile uint16_t identifier;
    volatile uint16_t status;
    volatile uint32_t rsvd1;
} Resp_Queue;

typedef struct NDCstate {
    volatile struct NDC_Cap* cap;
    volatile uint16_t* cpu_total_util;
    volatile struct Queue_Info* q_head_tail;
    volatile struct Kernel_Slot* stored_kernel_list[NDC_MAX_KERNEL_SLOT_COUNT];
    volatile struct Req_Queue* req_queue[NDC_REQ_QUEUE_SIZE];
    volatile struct Resp_Queue* resp_queue[NDC_RESP_QUEUE_SIZE];
} NDCstate;

#endif /* NDC_API_CXL_MEM_H */
