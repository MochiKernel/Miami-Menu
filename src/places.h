/* Places to teleport to. Coordinates from bizkut/OpenLeonidaLoader's place table (a few picked from 1550). */
typedef struct { const char *name; float x, y, z; } Place;
static const Place PLACES[] = {
    { "Jason's House",         -2352, -5523,   8 },
    { "Highest rooftop bar",    -577,  -594, 184 },
    { "Shady Grove Mall",       -792,  -253,   3 },
    { "Flea market",           -2800,   695,   4 },
    { "Ocean Beach",            2124,   315,   4 },
    { "Ocean Beach (south)",    2016,   -56,   4 },
    { "Ocean Beach shops",      1683,  1344,   4 },
    { "Boardwalk hotels",       1916,   575,   4 },
    { "Downtown cafes",         -302,   164,   9 },
    { "Airport (VCIA)",        -2337,  -764,  10 },
    { "Wildland Zoo",            295,   331,   5 },
};
