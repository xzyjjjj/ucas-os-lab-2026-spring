#include <e1000.h>
#include <type.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/list.h>
#include <os/smp.h>

static LIST_HEAD(send_block_queue);
static LIST_HEAD(recv_block_queue);

int do_net_send(void *txpacket, int length)
{
    // TODO: [p5-task1] Transmit one network packet via e1000 device
    if (txpacket == NULL || length <= 0) {
        return 0;
    }

    // TODO: [p5-task3] Call do_block when e1000 transmit queue is full
    // TODO: [p5-task4] Enable TXQE interrupt if transmit queue is full
    return e1000_transmit(txpacket, length);
}

int do_net_recv(void *rxbuffer, int pkt_num, int *pkt_lens)
{
    // TODO: [p5-task2] Receive one network packet via e1000 device
    if (rxbuffer == NULL || pkt_lens == NULL || pkt_num <= 0) {
        return 0;
    }

    int nbytes = 0;
    uint8_t *buf = (uint8_t *)rxbuffer;
    for (int i = 0; i < pkt_num; i++) {
        int length = e1000_poll(buf);
        pkt_lens[i] = length;
        buf += length;
        nbytes += length;
    }
    // TODO: [p5-task3] Call do_block when there is no packet on the way

    return nbytes;  // bytes it has received
}

void net_handle_irq(void)
{
    // TODO: [p5-task4] Handle interrupts from network device
}
