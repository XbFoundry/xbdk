#include <gtest/gtest.h>

#include <cstdio>
#include <nxdk/storage.h>
#include <usbh_lib.h>
#include <windows.h>

extern "C" {
#include "bt_bonds.h"
}

TEST(LibusbohciPackage, InitializesUsbHostAndClassDrivers)
{
    usbh_core_init();
    usbh_cdc_init();
    usbh_hid_init();
    usbh_uac_init();
    usbh_uvc_init();
    EXPECT_EQ(usbh_umas_init(), USBH_OK);
    usbh_core_deinit();
}

namespace {

// A locally administered adapter address reserved for this test.
constexpr uint8_t test_radio[BT_ADDRESS_SIZE] = {0x64, 0, 0, 0x6b, 0x64, 0x02};

class BluetoothBondStorage : public testing::Test {
  protected:
    BluetoothBonds bonds{};
    char snapshots[2][MAX_PATH]{};

    void SetUp() override
    {
        char root[NXDK_SHARED_STORAGE_PATH_LENGTH];
        ASSERT_TRUE(nxGetSharedStoragePath(root));
        for (unsigned i = 0; i < 2; ++i) {
            std::snprintf(snapshots[i], sizeof(snapshots[i]), "%s" NXDK_BLUETOOTH_DIRECTORY "\\02646b000064.br4.%u", root, i);
            if (GetFileAttributesA(snapshots[i]) != INVALID_FILE_ATTRIBUTES) {
                ASSERT_TRUE(DeleteFileA(snapshots[i]));
            }
        }
    }

    void TearDown() override
    {
        bt_bonds_clear(&bonds);
        for (const auto &path : snapshots) {
            if (*path && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) {
                EXPECT_TRUE(DeleteFileA(path));
            }
        }
    }

    static BluetoothBond make_bond(uint8_t id)
    {
        BluetoothBond bond{};
        bond.address[0] = id;
        bond.address[BT_ADDRESS_SIZE - 1] = 0x02;
        bond.key[0] = id ^ 0xa5;
        return bond;
    }
};

} // namespace

TEST_F(BluetoothBondStorage, PersistsMoreThan16BondsAndRecoversFromTruncation)
{
    constexpr uint8_t count = 18;
    bt_bonds_load(&bonds, test_radio);
    ASSERT_TRUE(bonds.persistent);
    ASSERT_EQ(bonds.count, 0u);
    for (uint8_t id = 1; id <= count; ++id) {
        const auto bond = make_bond(id);
        ASSERT_TRUE(bt_bonds_save(&bonds, &bond));
    }

    bt_bonds_load(&bonds, test_radio);
    ASSERT_TRUE(bonds.persistent);
    ASSERT_EQ(bonds.count, count);
    for (uint8_t id = 1; id <= count; ++id) {
        const auto expected = make_bond(id);
        const auto *saved = bt_bonds_find(&bonds, expected.address);
        ASSERT_NE(saved, nullptr);
        EXPECT_EQ(saved->key[0], expected.key[0]);
    }

    const auto *newest = snapshots[bonds.generation & 1];
    ASSERT_NE(GetFileAttributesA(newest), INVALID_FILE_ATTRIBUTES);
    HANDLE file = CreateFileA(newest, GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    ASSERT_NE(file, INVALID_HANDLE_VALUE);
    ASSERT_TRUE(CloseHandle(file));

    bt_bonds_load(&bonds, test_radio);
    ASSERT_TRUE(bonds.persistent);
    ASSERT_EQ(bonds.count, count - 1u);
    const auto oldest = make_bond(1);
    const auto previous = make_bond(count - 1);
    const auto lost = make_bond(count);
    ASSERT_NE(bt_bonds_find(&bonds, oldest.address), nullptr);
    const auto *recovered = bt_bonds_find(&bonds, previous.address);
    ASSERT_NE(recovered, nullptr);
    EXPECT_EQ(recovered->key[0], previous.key[0]);
    EXPECT_EQ(bt_bonds_find(&bonds, lost.address), nullptr);
}
