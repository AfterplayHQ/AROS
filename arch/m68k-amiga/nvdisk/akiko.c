/*
    Copyright (C) 2026, The AROS Development Team. All rights reserved.

    CD32 Akiko 24C08 nonvolatile storage backend.
*/

#include "nvdisk_intern.h"
#include "nvdisk_arch.h"

#include <exec/memory.h>
#include <exec/semaphores.h>
#include <proto/exec.h>

#include <string.h>

#define AKIKO_ID_ADDR       (*(volatile UWORD *)0x00b80002)
#define AKIKO_ID_MAGIC      0xcafe
#define AKIKO_I2C_LINES     (*(volatile UBYTE *)0x00b80030)
#define AKIKO_I2C_DIRECTION (*(volatile UBYTE *)0x00b80032)

#define I2C_SCL 0x80
#define I2C_SDA 0x40

#define EEPROM_SIZE         1024
#define EEPROM_PAGE_SIZE    16
#define EEPROM_RECORD_START 0x18

#define RECORD_APP          0x20
#define RECORD_ITEM         0x40
#define RECORD_LENGTH       0x60
#define RECORD_END          0xa0
#define RECORD_TYPE_MASK    0xe0
#define RECORD_VALUE_MASK   0x1f

/*
 * The image, as Kickstart 3.1 (CD32) writes it: a header of 24 bytes, then
 * for each application
 *   RECORD_APP | name length, name, and its items:
 *     RECORD_ITEM | name length, age, name,
 *     RECORD_LENGTH | length >> 8, length & 0xff, data
 * and RECORD_END after the last one.  The age is 1 for the item used last.
 * When there is no room, the oldest items make way for a new one, unless they
 * are protected (RECORD_LOCKED in the age byte).
 */
#define RECORD_LOCKED       0x80
#define RECORD_AGE_MASK     0x7f

#define ITEM_OVERHEAD       4   /* marker, age, length (2) */
/* What the smallest names and the end marker take from the largest item */
#define NAMES_OVERHEAD      (1 + 1 + ITEM_OVERHEAD + 1 + 1)

#define NV_NODESIZE (sizeof(struct NVEntry) + 32)

struct AkikoItem
{
    ULONG app;
    ULONG item;
    ULONG age;
    ULONG data;
    ULONG length;
    ULONG end;
};

#define AKIKO_LOCATION ((BPTR)-1)

static struct SignalSemaphore *akiko_lock(struct NVDBase *base)
{
    return (struct SignalSemaphore *)base->nvd_DOSBase;
}

static void i2c_delay(void)
{
    volatile UBYTE value = 0;
    unsigned int i;

    /* Akiko register accesses use the slow peripheral bus.  Extra reads keep
     * the software clock below the 24C08's 100 kHz limit on a CD32. */
    for (i = 0; i < 8; i++)
        value = AKIKO_I2C_LINES;
    (void)value;
}

/*
 * Both lines are open drain: a line is low while it is an output, and high
 * (pulled up) while it is an input.  The output latch follows the direction
 * register.  A real 24C08 does not need that, but emulators that look at the
 * latch only would see no clock at all if it stayed at 0.  Reading the data
 * register returns the pins, so the latch is worked out from the direction.
 */
static void i2c_drive(UBYTE lines)
{
    UBYTE direction = AKIKO_I2C_DIRECTION | lines;

    AKIKO_I2C_LINES = ~direction & (I2C_SCL | I2C_SDA);
    AKIKO_I2C_DIRECTION = direction;
    i2c_delay();
}

static void i2c_release(UBYTE lines)
{
    UBYTE direction = AKIKO_I2C_DIRECTION & ~lines;

    AKIKO_I2C_DIRECTION = direction;
    AKIKO_I2C_LINES = ~direction & (I2C_SCL | I2C_SDA);
    i2c_delay();
}

static void i2c_start(void)
{
    i2c_release(I2C_SDA | I2C_SCL);
    i2c_drive(I2C_SDA);
    i2c_drive(I2C_SCL);
}

static void i2c_stop(void)
{
    i2c_drive(I2C_SDA);
    i2c_release(I2C_SCL);
    i2c_release(I2C_SDA);
}

static BOOL i2c_write_byte(UBYTE value)
{
    unsigned int bit;
    BOOL ack;

    for (bit = 0; bit < 8; bit++)
    {
        if (value & 0x80)
            i2c_release(I2C_SDA);
        else
            i2c_drive(I2C_SDA);
        i2c_release(I2C_SCL);
        i2c_drive(I2C_SCL);
        value <<= 1;
    }

    i2c_release(I2C_SDA);
    i2c_release(I2C_SCL);
    ack = (AKIKO_I2C_LINES & I2C_SDA) == 0;
    i2c_drive(I2C_SCL);
    return ack;
}

static UBYTE i2c_read_byte(BOOL last)
{
    UBYTE value = 0;
    unsigned int bit;

    i2c_release(I2C_SDA);
    for (bit = 0; bit < 8; bit++)
    {
        i2c_release(I2C_SCL);
        value = (value << 1) | ((AKIKO_I2C_LINES & I2C_SDA) != 0);
        i2c_drive(I2C_SCL);
    }

    if (last)
        i2c_release(I2C_SDA);
    else
        i2c_drive(I2C_SDA);
    i2c_release(I2C_SCL);
    i2c_drive(I2C_SCL);
    i2c_release(I2C_SDA);
    return value;
}

static UBYTE eeprom_device(ULONG address, BOOL read)
{
    /* The 24C08 carries address bits A9:A8 in control-byte bits 2:1. */
    return 0xa0 | ((address >> 7) & 6) | (read ? 1 : 0);
}

static BOOL eeprom_read(UBYTE *data)
{
    ULONG address;

    for (address = 0; address < EEPROM_SIZE; address += 256)
    {
        ULONG i;

        i2c_start();
        if (!i2c_write_byte(eeprom_device(address, FALSE)) ||
            !i2c_write_byte((UBYTE)address))
        {
            i2c_stop();
            return FALSE;
        }
        i2c_start();
        if (!i2c_write_byte(eeprom_device(address, TRUE)))
        {
            i2c_stop();
            return FALSE;
        }
        for (i = 0; i < 256; i++)
            data[address + i] = i2c_read_byte(i == 255);
        i2c_stop();
    }
    return TRUE;
}

static BOOL eeprom_wait_ready(ULONG address)
{
    unsigned int retry;

    /* ACK polling accommodates modern EEPROMs with a 5 ms page-write cycle,
     * as well as the unusually fast original Atmel part. */
    for (retry = 0; retry < 4096; retry++)
    {
        BOOL ready;
        i2c_start();
        ready = i2c_write_byte(eeprom_device(address, FALSE));
        i2c_stop();
        if (ready)
            return TRUE;
    }
    return FALSE;
}

static BOOL eeprom_write_page(ULONG address, const UBYTE *data)
{
    ULONG i;

    i2c_start();
    if (!i2c_write_byte(eeprom_device(address, FALSE)) ||
        !i2c_write_byte((UBYTE)address))
    {
        i2c_stop();
        return FALSE;
    }
    for (i = 0; i < EEPROM_PAGE_SIZE; i++)
    {
        if (!i2c_write_byte(data[i]))
        {
            i2c_stop();
            return FALSE;
        }
    }
    i2c_stop();
    return eeprom_wait_ready(address);
}

static BOOL eeprom_write_changed(const UBYTE *old, const UBYTE *data)
{
    ULONG address;

    for (address = 0; address < EEPROM_SIZE; address += EEPROM_PAGE_SIZE)
    {
        if (memcmp(old + address, data + address, EEPROM_PAGE_SIZE) != 0 &&
            !eeprom_write_page(address, data + address))
            return FALSE;
    }
    return TRUE;
}

static BOOL image_valid(const UBYTE *image)
{
    return image[0] == 0x00 && image[1] == 0x56 &&
        image[2] == 0xa9 && image[3] == 0x00;
}

static void image_init(UBYTE *image)
{
    memset(image, 0, EEPROM_SIZE);
    image[0] = 0x00;
    image[1] = 0x56;
    image[2] = 0xa9;
    image[3] = 0x00;
    image[EEPROM_RECORD_START] = RECORD_END;
}

static int folded_char(UBYTE value)
{
    if (value >= 'A' && value <= 'Z')
        value += 'a' - 'A';
    return value;
}

static BOOL name_equal(const UBYTE *stored, ULONG length,
    CONST_STRPTR wanted)
{
    ULONG i;

    if (strlen(wanted) != length)
        return FALSE;
    for (i = 0; i < length; i++)
    {
        if (folded_char(stored[i]) != folded_char((UBYTE)wanted[i]))
            return FALSE;
    }
    return TRUE;
}

static BOOL parse_item(const UBYTE *image, ULONG app, ULONG item,
    struct AkikoItem *parsed)
{
    ULONG itemLength = image[item] & RECORD_VALUE_MASK;
    ULONG lengthMarker = item + 2 + itemLength;

    if (lengthMarker + 1 >= EEPROM_SIZE ||
        (image[lengthMarker] & RECORD_TYPE_MASK) != RECORD_LENGTH)
        return FALSE;
    parsed->app = app;
    parsed->item = item;
    parsed->age = item + 1;
    parsed->length = ((ULONG)(image[lengthMarker] & RECORD_VALUE_MASK) << 8) |
        image[lengthMarker + 1];
    parsed->data = lengthMarker + 2;
    parsed->end = parsed->data + parsed->length;
    return parsed->end < EEPROM_SIZE;
}

/*
 * Step to the next item.  Start with *pos = EEPROM_RECORD_START, *app = 0.
 * Returns 1 for an item, 0 at the end marker (at *pos), -1 for a bad image.
 */
static int next_item(const UBYTE *image, ULONG *pos, ULONG *app,
    struct AkikoItem *item)
{
    while (*pos < EEPROM_SIZE)
    {
        UBYTE marker = image[*pos];
        ULONG type = marker & RECORD_TYPE_MASK;

        if (marker == RECORD_END)
            return 0;
        if (type == RECORD_APP)
        {
            *app = *pos;
            *pos += 1 + (marker & RECORD_VALUE_MASK);
        }
        else if (type == RECORD_ITEM && *app != 0)
        {
            if (!parse_item(image, *app, *pos, item))
                return -1;
            *pos = item->end;
            return 1;
        }
        else
            return -1;
    }
    return -1;
}

static BOOL is_app(const UBYTE *image, const struct AkikoItem *item,
    CONST_STRPTR appName)
{
    return name_equal(image + item->app + 1,
        image[item->app] & RECORD_VALUE_MASK, appName);
}

static BOOL find_item(const UBYTE *image, CONST_STRPTR wantedApp,
    CONST_STRPTR wantedItem, struct AkikoItem *found)
{
    ULONG pos = EEPROM_RECORD_START, app = 0;

    while (next_item(image, &pos, &app, found) > 0)
    {
        if (is_app(image, found, wantedApp) &&
            name_equal(image + found->item + 2,
                image[found->item] & RECORD_VALUE_MASK, wantedItem))
            return TRUE;
    }
    return FALSE;
}

/* The end marker, and the end of the application's last item (0: none) */
static BOOL image_end(const UBYTE *image, CONST_STRPTR appName, ULONG *end,
    ULONG *appEnd)
{
    ULONG pos = EEPROM_RECORD_START, app = 0;
    struct AkikoItem item;
    int state;

    *appEnd = 0;
    while ((state = next_item(image, &pos, &app, &item)) > 0)
    {
        if (is_app(image, &item, appName))
            *appEnd = item.end;
    }
    *end = pos;
    return state == 0;
}

/* Take an item out, and its application with its last item */
static void remove_item(UBYTE *image, const struct AkikoItem *item)
{
    ULONG start = item->item;
    ULONG next = image[item->end] & RECORD_TYPE_MASK;

    if (start == item->app + 1 + (image[item->app] & RECORD_VALUE_MASK) &&
        next != RECORD_ITEM)
        start = item->app;
    memmove(image + start, image + item->end, EEPROM_SIZE - item->end);
}

/* Remove the oldest item that is not protected, but not the one at 'keep' */
static BOOL remove_oldest(UBYTE *image, ULONG keep)
{
    ULONG pos = EEPROM_RECORD_START, app = 0;
    struct AkikoItem item, oldest;
    int age = -1;

    while (next_item(image, &pos, &app, &item) > 0)
    {
        UBYTE value = image[item.age];

        if (item.item != keep && !(value & RECORD_LOCKED) &&
            (int)(value & RECORD_AGE_MASK) > age)
        {
            age = value & RECORD_AGE_MASK;
            oldest = item;
        }
    }
    if (age < 0)
        return FALSE;
    remove_item(image, &oldest);
    return TRUE;
}

/* Make an item the one used last: what was used since then gets older */
static void touch_item(UBYTE *image, const struct AkikoItem *used)
{
    ULONG pos = EEPROM_RECORD_START, app = 0;
    UBYTE usedAge = image[used->age] & RECORD_AGE_MASK;
    struct AkikoItem item;

    while (next_item(image, &pos, &app, &item) > 0)
    {
        UBYTE age = image[item.age] & RECORD_AGE_MASK;

        if (item.item != used->item && age < RECORD_AGE_MASK &&
            (usedAge == 0 || age < usedAge))
            image[item.age]++;
    }
    image[used->age] = (image[used->age] & RECORD_LOCKED) | 1;
}

static UBYTE *load_images(UBYTE **oldImage)
{
    UBYTE *memory = AllocVec(EEPROM_SIZE * 2, MEMF_ANY);

    if (!memory)
        return NULL;
    *oldImage = memory;
    if (!eeprom_read(memory))
    {
        FreeVec(memory);
        return NULL;
    }
    CopyMem(memory, memory + EEPROM_SIZE, EEPROM_SIZE);
    if (!image_valid(memory + EEPROM_SIZE))
        image_init(memory + EEPROM_SIZE);
    return memory + EEPROM_SIZE;
}

BOOL NVDisk_ArchInit(struct NVDBase *base)
{
    struct SignalSemaphore *semaphore;

    if (AKIKO_ID_ADDR != AKIKO_ID_MAGIC)
        return FALSE;
    semaphore = AllocMem(sizeof(*semaphore), MEMF_PUBLIC | MEMF_CLEAR);
    if (!semaphore)
        return FALSE;
    InitSemaphore(semaphore);
    base->nvd_location = AKIKO_LOCATION;
    base->nvd_DOSBase = (struct Library *)semaphore;
    return TRUE;
}

BOOL NVDisk_ArchActive(const struct NVDBase *base)
{
    return base->nvd_location == AKIKO_LOCATION;
}

void NVDisk_ArchExpunge(struct NVDBase *base)
{
    FreeMem(base->nvd_DOSBase, sizeof(struct SignalSemaphore));
}

APTR NVDisk_ArchRead(struct NVDBase *base, CONST_STRPTR appName,
    CONST_STRPTR itemName)
{
    UBYTE *oldImage;
    UBYTE *image;
    APTR result = NULL;
    struct AkikoItem item;

    ObtainSemaphore(akiko_lock(base));
    image = load_images(&oldImage);
    if (image && find_item(image, appName, itemName, &item))
    {
        result = AllocVec(item.length, MEMF_ANY);
        if (result)
        {
            CopyMem(image + item.data, result, item.length);
            touch_item(image, &item);
            eeprom_write_changed(oldImage, image);
        }
    }
    if (image)
        FreeVec(oldImage);
    ReleaseSemaphore(akiko_lock(base));
    return result;
}

LONG NVDisk_ArchWrite(struct NVDBase *base, CONST_STRPTR appName,
    CONST_STRPTR itemName, CONST_APTR data, ULONG length)
{
    UBYTE *oldImage;
    UBYTE *image;
    struct AkikoItem item;
    ULONG end, appEnd, appLength = strlen(appName);
    ULONG itemLength = strlen(itemName);
    LONG result = NVERR_FAIL;

    if (appLength > 31 || itemLength > 31)
        return NVERR_BADNAME;
    if (length > EEPROM_SIZE)
        return NVERR_FAIL;

    ObtainSemaphore(akiko_lock(base));
    image = load_images(&oldImage);
    if (!image)
        goto out;

    for (;;)
    {
        BOOL found = find_item(image, appName, itemName, &item);
        ULONG newEnd;

        if (!image_end(image, appName, &end, &appEnd))
            goto free;
        if (found)
            newEnd = end - item.length + length;
        else
            newEnd = end + (appEnd ? 0 : 1 + appLength) +
                ITEM_OVERHEAD + itemLength + length;
        if (newEnd < EEPROM_SIZE)
        {
            if (!found)
            {
                ULONG pos = appEnd ? appEnd : end;
                ULONG size = newEnd - end - length;

                /* A new item without data: after the application's others,
                 * or with its application at the end */
                memmove(image + pos + size, image + pos, end + 1 - pos);
                end += size;
                if (!appEnd)
                {
                    image[pos++] = RECORD_APP | appLength;
                    CopyMem(appName, image + pos, appLength);
                    pos += appLength;
                }
                image[pos++] = RECORD_ITEM | itemLength;
                image[pos++] = 0;
                CopyMem(itemName, image + pos, itemLength);
                pos += itemLength;
                image[pos++] = RECORD_LENGTH;
                image[pos++] = 0;
                if (!find_item(image, appName, itemName, &item))
                    goto free;
            }
            break;
        }
        if (!remove_oldest(image, found ? item.item : 0))
            goto free;
    }

    memmove(image + item.data + length, image + item.end, end + 1 - item.end);
    image[item.data - 2] = RECORD_LENGTH | (length >> 8);
    image[item.data - 1] = length;
    CopyMem(data, image + item.data, length);
    touch_item(image, &item);

    result = eeprom_write_changed(oldImage, image) ? 0 : NVERR_FATAL;
free:
    FreeVec(oldImage);
out:
    ReleaseSemaphore(akiko_lock(base));
    return result;
}

BOOL NVDisk_ArchDelete(struct NVDBase *base, CONST_STRPTR appName,
    CONST_STRPTR itemName)
{
    UBYTE *oldImage;
    UBYTE *image;
    struct AkikoItem item;
    BOOL result = FALSE;

    ObtainSemaphore(akiko_lock(base));
    image = load_images(&oldImage);
    if (image && find_item(image, appName, itemName, &item) &&
        !(image[item.age] & RECORD_LOCKED))
    {
        remove_item(image, &item);
        result = eeprom_write_changed(oldImage, image);
    }
    if (image)
        FreeVec(oldImage);
    ReleaseSemaphore(akiko_lock(base));
    return result;
}

BOOL NVDisk_ArchInfo(struct NVDBase *base, struct NVInfo *info)
{
    UBYTE *oldImage;
    UBYTE *image;
    ULONG pos = EEPROM_RECORD_START, app = 0, countedApp = 0;
    struct AkikoItem item;

    ObtainSemaphore(akiko_lock(base));
    image = load_images(&oldImage);
    ReleaseSemaphore(akiko_lock(base));
    if (!image)
        return FALSE;

    info->nvi_MaxStorage = EEPROM_SIZE - EEPROM_RECORD_START;
    info->nvi_FreeStorage = info->nvi_MaxStorage - NAMES_OVERHEAD;
    /* All that is not protected makes way for a new item */
    while (next_item(image, &pos, &app, &item) > 0)
    {
        ULONG used = item.end - item.item;

        if (!(image[item.age] & RECORD_LOCKED))
            continue;
        if (countedApp != item.app)
            used += 1 + (image[item.app] & RECORD_VALUE_MASK);
        countedApp = item.app;
        if (used > info->nvi_FreeStorage)
            used = info->nvi_FreeStorage;
        info->nvi_FreeStorage -= used;
    }
    FreeVec(oldImage);
    return TRUE;
}

BOOL NVDisk_ArchProtect(struct NVDBase *base, CONST_STRPTR appName,
    CONST_STRPTR itemName, ULONG mask)
{
    UBYTE *oldImage;
    UBYTE *image;
    struct AkikoItem item;
    BOOL result = FALSE;

    ObtainSemaphore(akiko_lock(base));
    image = load_images(&oldImage);
    if (image && find_item(image, appName, itemName, &item))
    {
        image[item.age] = (mask & NVEF_DELETE) ? RECORD_LOCKED : 0;
        result = eeprom_write_changed(oldImage, image);
    }
    if (image)
        FreeVec(oldImage);
    ReleaseSemaphore(akiko_lock(base));
    return result;
}

struct MinList *NVDisk_ArchList(struct NVDBase *base, CONST_STRPTR appName)
{
    UBYTE *oldImage;
    UBYTE *image;
    struct MinList *result;
    struct NVEntry *entry;
    struct AkikoItem item;
    ULONG pos = EEPROM_RECORD_START, app = 0, count = 0;

    ObtainSemaphore(akiko_lock(base));
    image = load_images(&oldImage);
    ReleaseSemaphore(akiko_lock(base));
    if (!image)
        return NULL;

    while (next_item(image, &pos, &app, &item) > 0)
    {
        if (is_app(image, &item, appName))
            count++;
    }

    /* An application without items gets an empty list */
    result = AllocVec(sizeof(*result) + count * NV_NODESIZE, MEMF_CLEAR);
    if (result)
    {
        NEWLIST((struct List *)result);
        entry = (struct NVEntry *)(result + 1);
        pos = EEPROM_RECORD_START;
        app = 0;
        while (next_item(image, &pos, &app, &item) > 0)
        {
            if (!is_app(image, &item, appName))
                continue;
            entry->nve_Name = (STRPTR)(entry + 1);
            CopyMem(image + item.item + 2, entry->nve_Name,
                image[item.item] & RECORD_VALUE_MASK);
            entry->nve_Size = item.length;
            entry->nve_Protection =
                (image[item.age] & RECORD_LOCKED) ? NVEF_DELETE : 0;
            AddTail((struct List *)result, (struct Node *)entry);
            entry = (struct NVEntry *)((UBYTE *)entry + NV_NODESIZE);
        }
    }
    FreeVec(oldImage);
    return result;
}
