/* USER CODE BEGIN Header */
/**
 ******************************************************************************
  * @file    user_diskio.c
  * @brief   This file includes a diskio driver skeleton to be completed by the user.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
 /* USER CODE END Header */

#ifdef USE_OBSOLETE_USER_CODE_SECTION_0
/*
 * Warning: the user section 0 is no more in use (starting from CubeMx version 4.16.0)
 * To be suppressed in the future.
 * Kept to ensure backward compatibility with previous CubeMx versions when
 * migrating projects.
 * User code previously added there should be copied in the new user sections before
 * the section contents can be deleted.
 */
/* USER CODE BEGIN 0 */
/* USER CODE END 0 */
#endif

/* USER CODE BEGIN DECL */

/* Includes ------------------------------------------------------------------*/
#include <string.h>
#include "ff_gen_drv.h"

/* The card itself is a C++ class; sd_disk.h is the C-callable face of it, so
   that this file - which CubeMX regenerates, keeping only these USER CODE
   sections - carries the translation into FatFs's vocabulary and nothing more. */
#include "sd_disk.h"

/* Private typedef -----------------------------------------------------------*/
/* Private define ------------------------------------------------------------*/

/* Private variables ---------------------------------------------------------*/
/* Disk status */
static volatile DSTATUS Stat = STA_NOINIT;

/* USER CODE END DECL */

/* Private function prototypes -----------------------------------------------*/
DSTATUS USER_initialize (BYTE pdrv);
DSTATUS USER_status (BYTE pdrv);
DRESULT USER_read (BYTE pdrv, BYTE *buff, DWORD sector, UINT count);
#if _USE_WRITE == 1
  DRESULT USER_write (BYTE pdrv, const BYTE *buff, DWORD sector, UINT count);
#endif /* _USE_WRITE == 1 */
#if _USE_IOCTL == 1
  DRESULT USER_ioctl (BYTE pdrv, BYTE cmd, void *buff);
#endif /* _USE_IOCTL == 1 */

Diskio_drvTypeDef  USER_Driver =
{
  USER_initialize,
  USER_status,
  USER_read,
#if  _USE_WRITE
  USER_write,
#endif  /* _USE_WRITE == 1 */
#if  _USE_IOCTL == 1
  USER_ioctl,
#endif /* _USE_IOCTL == 1 */
};

/* Private functions ---------------------------------------------------------*/

/**
  * @brief  Initializes a Drive
  * @param  pdrv: Physical drive number (0..)
  * @retval DSTATUS: Operation status
  */
DSTATUS USER_initialize (
	BYTE pdrv           /* Physical drive nmuber to identify the drive */
)
{
  /* USER CODE BEGIN INIT */
    /* Reports rather than initialises, and deliberately so. Bringing the card
       up belongs to the logger, which owns the retry cadence docs/spec.md §5
       asks for - and this could not be relied on for it in any case: the
       wrapper in Middlewares calls us only while its own is_initialized flag
       is clear and sets that flag on the first success, so a bring-up placed
       here would run a second time every interval until a card came up, and
       never again once one did. With the work in one place, an absent card
       also reports FR_NOT_READY rather than FR_DISK_ERR. */
    Stat = sd_disk_ready() ? 0 : STA_NOINIT;
    return Stat;
  /* USER CODE END INIT */
}

/**
  * @brief  Gets Disk Status
  * @param  pdrv: Physical drive number (0..)
  * @retval DSTATUS: Operation status
  */
DSTATUS USER_status (
	BYTE pdrv       /* Physical drive number to identify the drive */
)
{
  /* USER CODE BEGIN STATUS */
    /* Believed, not known: a card pulled from the socket leaves a bus that
       still looks idle, so this stays clear until an operation fails against
       it. The retry that docs/spec.md §5 asks for therefore gates on a failed
       f_* call, never on this bit. */
    Stat = sd_disk_ready() ? 0 : STA_NOINIT;
    return Stat;
  /* USER CODE END STATUS */
}

/**
  * @brief  Reads Sector(s)
  * @param  pdrv: Physical drive number (0..)
  * @param  *buff: Data buffer to store read data
  * @param  sector: Sector address (LBA)
  * @param  count: Number of sectors to read (1..128)
  * @retval DRESULT: Operation result
  */
DRESULT USER_read (
	BYTE pdrv,      /* Physical drive nmuber to identify the drive */
	BYTE *buff,     /* Data buffer to store read data */
	DWORD sector,   /* Sector address in LBA */
	UINT count      /* Number of sectors to read */
)
{
  /* USER CODE BEGIN READ */
    /* Asked of the card, not of Stat: Stat changes only in the two functions
       above, and the wrapper in Middlewares latches disk_initialize's first
       success, so after a card is removed it still claims the drive is up. */
    if (!sd_disk_ready()) return RES_NOTRDY;
    /* One error for everything the card can fail at: RES_WRPRT needs a
       write-protect line this module does not bring out, and the finer reason
       is in sd_disk_card().stage(), where a person can read it. */
    return sd_disk_read(buff, sector, count) ? RES_OK : RES_ERROR;
  /* USER CODE END READ */
}

/**
  * @brief  Writes Sector(s)
  * @param  pdrv: Physical drive number (0..)
  * @param  *buff: Data to be written
  * @param  sector: Sector address (LBA)
  * @param  count: Number of sectors to write (1..128)
  * @retval DRESULT: Operation result
  */
#if _USE_WRITE == 1
DRESULT USER_write (
	BYTE pdrv,          /* Physical drive nmuber to identify the drive */
	const BYTE *buff,   /* Data to be written */
	DWORD sector,       /* Sector address in LBA */
	UINT count          /* Number of sectors to write */
)
{
  /* USER CODE BEGIN WRITE */
    /* Asked of the card, for the reason USER_read gives. */
    if (!sd_disk_ready()) return RES_NOTRDY;
    return sd_disk_write(buff, sector, count) ? RES_OK : RES_ERROR;
  /* USER CODE END WRITE */
}
#endif /* _USE_WRITE == 1 */

/**
  * @brief  I/O control operation
  * @param  pdrv: Physical drive number (0..)
  * @param  cmd: Control code
  * @param  *buff: Buffer to send/receive control data
  * @retval DRESULT: Operation result
  */
#if _USE_IOCTL == 1
DRESULT USER_ioctl (
	BYTE pdrv,      /* Physical drive nmuber (0..) */
	BYTE cmd,       /* Control code */
	void *buff      /* Buffer to send/receive control data */
)
{
  /* USER CODE BEGIN IOCTL */
    /* Asked of the card, for the reason USER_read gives: answering "synced"
       out of a stale Stat would be the loudest of the three lies, since
       CTRL_SYNC is what f_close reports its success on. */
    if (!sd_disk_ready()) return RES_NOTRDY;

    switch (cmd)
    {
    case CTRL_SYNC:
      /* Nothing is held back to flush: sd_disk_write() returns only after the
         card has finished programming the block (the busy wait at the end of
         SdCard::writeData), and this driver keeps no write cache. */
      return RES_OK;

    default:
      /* Every other generic code is conditional on a setting this project
         turns off, so being asked for one means an assumption here is wrong -
         better said out loud than answered with a plausible number.
         GET_SECTOR_COUNT and GET_BLOCK_SIZE serve f_mkfs (_USE_MKFS 0);
         GET_SECTOR_SIZE is only asked when _MIN_SS != _MAX_SS (both 512);
         CTRL_TRIM needs _USE_TRIM. */
      return RES_PARERR;
    }
  /* USER CODE END IOCTL */
}
#endif /* _USE_IOCTL == 1 */

