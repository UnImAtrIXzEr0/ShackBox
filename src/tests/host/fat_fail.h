/* For a test that includes ../fs/fat.c (after it): a card write error
 * once @name's entry in @dir is written, as its old clusters are given
 * back: fat_write(), fat_delete() or fat_stream_end() then gives
 * E_NOTFREED (host_card_fail_after, host_card_failed). 1 if @dir holds
 * a file @name already. */
#ifndef FAT_FAIL_H
#define FAT_FAIL_H

static int fail_freeing(uint32_t dir, const char *name)
{
    char n83[11];
    uint32_t lba;
    int index, found;

    name83(name, n83);
    CHECK_EQ(dir_slot(dir, n83, &lba, &index, &found), 0);
    host_card_fail_after(lba, 1);
    return found;
}

#endif
