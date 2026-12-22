/* 不揮発メモリーの模擬の単体テスト。fsync だけを差し替え（リンカーの --wrap）、
 * 書いたあとフォルダも確定させているかと、それに失敗したときの動きを見る（SWR-013・SWR-014） */
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include "Bsw.h"
#include "unity.h"

#define BLOCK (7U)

const char *const Bsw_EcuName = "ecu_x";

static char Folder[] = "/tmp/nvm_XXXXXX";
static uint32_t FolderSyncs;
static bool FolderSyncFails;

int __wrap_fsync(int file);
int __wrap_fsync(int file)
{
    struct stat status;
    int result = 0;

    TEST_ASSERT_EQUAL_INT(0, fstat(file, &status));
    if (S_ISDIR(status.st_mode))
    {
        FolderSyncs++;
        result = FolderSyncFails ? -1 : 0;
    }
    return result;
}

void setUp(void)
{
    FolderSyncs = 0U;
    FolderSyncFails = false;
    (void)setenv("VECU_NVM_DIR", Folder, 1);
}

void tearDown(void)
{
}

static void SWR013_missing_block_is_factory_state(void)
{
    uint64_t value = 0U;

    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, NvM_ReadCounter(BLOCK, &value));
}

static void SWR013_missing_folder_is_an_error(void)
{
    uint64_t value = 0U;

    (void)setenv("VECU_NVM_DIR", "/tmp/nvm_no_such_folder", 1);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadCounter(BLOCK, &value));
}

static void SWR013_write_also_syncs_folder(void)
{
    uint64_t value = 0U;

    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteCounter(BLOCK, 42U));
    TEST_ASSERT_EQUAL_UINT32(1U, FolderSyncs);
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_ReadCounter(BLOCK, &value));
    TEST_ASSERT_TRUE(value == 42U);
}

static void SWR013_folder_sync_failure_is_reported(void)
{
    FolderSyncFails = true;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_WriteCounter(BLOCK, 43U));
}

int main(void)
{
    if (mkdtemp(Folder) == NULL)
    {
        return EXIT_FAILURE;
    }
    UNITY_BEGIN();
    RUN_TEST(SWR013_missing_block_is_factory_state);
    RUN_TEST(SWR013_missing_folder_is_an_error);
    RUN_TEST(SWR013_write_also_syncs_folder);
    RUN_TEST(SWR013_folder_sync_failure_is_reported);
    return UNITY_END();
}
