// The Wii U accounts behind a game's list of Miis: which account a Mii is of, and the picture of its face the console keeps for it.
#pragma once
#include <cstdint>
#include <vector>

namespace wiiu::mii_accounts {
struct Account {
    uint8_t slot;       // the console's number for it, 1 to 12
    bool current;       // the one signed in
    uint8_t mii_id[10]; // its Mii's id and the console that made it, as at 0x0C in a Mii's store data
};
std::vector<Account> all();
// the account's face, a square with alpha, as a .tex (builder/vcmenu.py); empty if the console has none
std::vector<uint8_t> face(uint8_t slot);
}  // namespace wiiu::mii_accounts
