/* Weapons the phone page can give. Each row is a grant action of the game that adds exactly that weapon,
   from firmanjml/gta6-web-menu src/weapon.c (43 verified there; these are the fun ones). */
typedef struct { const char *name; uint32_t spec, action, direct, preset, kit, quantity; uint8_t flags; } Weapon;
static const Weapon WEAPONS[] = {
    { "Rocket launcher",  0x1FEF3CBDu, 0x9EEC382Du, 0, 0x48F1A820u, 0, 0, 0x05 },
    { "Battle rifle (FRA)", 0xD20C3144u, 0x0E84ADD1u, 0, 0xA010C03Du, 0, 150, 0x00 },
    { "Machine gun",      0xF2FB85F4u, 0x2D58B65Eu, 0, 0x8DCFD363u, 0, 0, 0x04 },
    { "Assault rifle",    0x298D4E30u, 0x0A7C9E5Eu, 0, 0xAA958158u, 0, 0, 0x05 },
    { "Combat shotgun",   0xA4C51AAEu, 0x115BFFA1u, 0, 0x175C84CAu, 0, 0, 0x04 },
    { "Pistol (K17)",     0x5875B5DCu, 0x930E2566u, 0, 0x25DF60B3u, 0, 0, 0x00 },
    { ".357 revolver",    0x63900E61u, 0xE21D43A9u, 0, 0xD670EBE5u, 0, 0, 0x00 },
    { "Machete",          0xED6E6008u, 0x859497C4u, 0, 0x75828886u, 0, 0, 0x01 },
    { "Auto shotgun", 0x62315124u, 0x7C4F2DDBu, 0, 0x9A59E679u, 0, 0, 0x05 },
    { "Heavy MG (M350)", 0xD1882243u, 0x50D7BED9u, 0, 0x636719B7u, 0, 0, 0x04 },
    { "Heavy SMG (Vatra)", 0x5EA6E528u, 0x60363ED1u, 0, 0x57EFDA88u, 0, 0, 0x04 },
    { "Drum SMG (DW-9)", 0x42A2194Au, 0x3CD505E6u, 0, 0xE01E842Bu, 0, 0, 0x01 },
    { "Stun gun", 0xF591E1D5u, 0x8B7CEBCAu, 0, 0xA8DD9075u, 0, 3, 0x00 },
    { "Metal bat", 0xA856495Au, 0x9E6A8EA1u, 0, 0x7D7878F5u, 0, 0, 0x00 },
};
