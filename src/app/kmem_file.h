/* KEYER.TXT on the card for the keyer memories (kmem_file.c):
 * \SHACKBOX\CONFIG\KEYER.TXT (\IC-705 on an older card). The GUI task
 * asks with a buffer it lends (the page's, from the heap while it is
 * open); the remote task, the card's owner, reads the file into it or
 * writes it from it at its next turn. Only bytes cross: the GUI task
 * alone parses and formats (kmem.c), so the library's memories have one
 * task. */
#ifndef KMEM_FILE_H
#define KMEM_FILE_H

enum {
    KMEM_F_NONE,
    KMEM_F_BUSY,                        /* asked: the remote task's turn */
    KMEM_F_READ,                        /* read: kmem_file_len() bytes in the buffer */
    KMEM_F_SAVED,
    KMEM_F_NOFILE,                      /* none yet: the defaults stand */
    KMEM_F_BIG,                         /* past the buffer */
    KMEM_F_NOCARD,
    KMEM_F_FAILED,                      /* the card refused the write */
};

/* the GUI task */
void kmem_file_read(char *buf, int cap);
void kmem_file_write(const char *buf, int n);
int kmem_file_state(void);
int kmem_file_len(void);
void kmem_file_cancel(void);            /* the page closing: the buffer no longer lent */

/* the remote task */
void kmem_file_poll(void);

#endif
