// Each story sold separately keeps its own Zeni, Z Orbs, bag and battle shortcuts in the save, next to
// those of the main story. A New Power Awakens (stories 1 and 2) is played with the main story's.
inline int Purse(int story){return story>=3&&story<=8?story-2:0;}
inline game::U ZeniAt(game::U save,int purse){return save+0x38+4*purse;}
inline game::U OrbsAt(game::U save,int purse){return save+0x54+0x18*purse;}
inline game::U BagAt(game::U save,int purse){
    constexpr unsigned at[]={0,0x8400,0xf000,0x15c00,0x1d400,0x24c00,0x2c400};
    return save+0x1bce0+at[purse];
}
inline game::U ShortcutsAt(game::U save,int purse){return save+0x4fba0+0x60*purse;}
