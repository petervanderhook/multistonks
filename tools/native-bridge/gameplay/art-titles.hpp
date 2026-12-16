#pragma once
#include <iterator>
#include <span>
#include <string_view>

namespace stonks {
// Display only. Each list follows the zero-based frames of spr_art_0 through
// spr_art_3 in 0.11.0.5. Frame styles distinguish prints of the same painting.
inline std::string_view ArtTitle(unsigned rarity, unsigned frame) {
    static constexpr std::string_view common[]{
        /*  0 */ "Moss Glaze Vase", "Snow Glaze Vase", "Plum Glaze Vase",
        /*  3 */ "Honey Glaze Vase", "Amber Skyline", "Rose Cup",
        /*  6 */ "Copper Cup", "Silver Cup", "Ribbon Cup",
        /*  9 */ "Sunburst Cup", "Verdigris Cup", "Chestnut Doll in Scarlet",
        /* 12 */ "Chestnut Doll in Rose", "Chestnut Doll in Leaf Green", "Chestnut Doll in Ice Blue",
        /* 15 */ "Indigo Doll in Scarlet", "Indigo Doll in Rose", "Indigo Doll in Leaf Green",
        /* 18 */ "Indigo Doll in Ice Blue", "Biscuit Bear", "Biscuit Bear in Pink",
        /* 21 */ "Biscuit Bear in Pine", "Biscuit Bear in Red", "Snow Bear",
        /* 24 */ "Snow Bear in Pink", "Biscuit Bear at Christmas", "Biscuit Bear at Sea",
        /* 27 */ "Biscuit Bear on Safari", "Little Red Cap", "Snow Bear at Christmas",
        /* 30 */ "Snow Bear at Sea", "Snow Bear in Pine", "Snow Bear in Red",
        /* 33 */ "Snow Bear on Safari", "Sky Pup with Gold Paws", "Sky Pup with Rose Paws",
        /* 36 */ "Ash Pup with Gold Paws", "Ash Pup with Rose Paws", "Sand Pup with Gold Paws",
        /* 39 */ "Sand Pup with Rose Paws", "Twin Bows in Scarlet", "Twin Bows in Rose",
        /* 42 */ "Twin Bows in Leaf Green", "Twin Bows in Ice Blue", "Sunbeam Doll in Scarlet",
        /* 45 */ "Sunbeam Doll in Rose", "Sunbeam Doll in Leaf Green", "Sunbeam Doll in Ice Blue",
        /* 48 */ "Maple Doll in Scarlet", "Maple Doll in Rose", "Maple Doll in Leaf Green",
        /* 51 */ "Maple Doll in Ice Blue", "Cobalt Doll in Scarlet", "Cobalt Doll in Rose",
        /* 54 */ "Cobalt Doll in Leaf Green", "Twilight Scroll", "Gold Curl in Scarlet",
        /* 57 */ "Gold Curl in Rose", "Gold Curl in Leaf Green", "Gold Curl in Ice Blue",
        /* 60 */ "Wheat Doll in Scarlet", "Wheat Doll in Rose", "Wheat Doll in Leaf Green",
        /* 63 */ "Wheat Doll in Ice Blue", "Tin Robot - Brass Cuffs", "Tin Robot - Blue Cuffs",
        /* 66 */ "Golden Rider", "Blue Rider", "Green Rider",
        /* 69 */ "Victory Cup", "Victory Cup - Folded", "Lightning Strike",
        /* 72 */ "Lightning Strike - Folded", "Last Pin", "Last Pin - Folded",
        /* 75 */ "Field Goal", "Field Goal - Folded", "Silver Slugger",
        /* 78 */ "Silver Slugger - Folded", "Red Sprinter", "Red Sprinter - Folded",
        /* 81 */ "Scarlet Grin", "Cheshire Gold", "Garden in Pieces",
        /* 84 */ "Summer Lanterns", "Embers at Dusk", "Autumn Bonsai",
        /* 87 */ "Pine Bonsai", "Winter Branches",
    };
    static constexpr std::string_view uncommon[]{
        /*  0 */ "Sunlit Amphora", "Clay Amphora", "Cobalt Inlay Amphora",
        /*  3 */ "Candy Stripe Amphora", "Peony Amphora", "Jade Amphora",
        /*  6 */ "Frost Amphora", "Midnight Amphora", "Green Valley - Gilt",
        /*  9 */ "Harvest Road - Oak", "Harvest Road - Gilt", "Red Reflection - Oak",
        /* 12 */ "Red Reflection - Gilt", "Veil of Water - Oak", "Veil of Water - Gilt",
        /* 15 */ "Midnight Visitor - Oak", "Midnight Visitor - Gilt", "Green Valley - Oak",
        /* 18 */ "Silver Moon Plate", "Silver Constellation Plate", "Silver Band Plate",
        /* 21 */ "Silver Comet Plate", "Bronze Lattice Plate", "Bronze Arch Plate",
        /* 24 */ "Bronze Sun Plate", "Bronze Bridge Plate", "Wooden Doll - Amber",
        /* 27 */ "Wooden Doll - Sapphire", "Wooden Doll - Jade", "Wooden Doll - Ruby",
        /* 30 */ "Smokehouse Guitar", "Electric Lagoon", "Honeywood Guitar",
        /* 33 */ "Festival Drum", "Blossom Print", "Crimson Branch Print",
        /* 36 */ "Twin Moons Scroll",
    };
    static constexpr std::string_view rare[]{
        /*  0 */ "The Starry Night", "By the Pond - Oak", "By the Pond - Brass",
        /*  3 */ "By the Pond - Gilt", "The Great Wave - Oak", "The Great Wave - Brass",
        /*  6 */ "The Great Wave - Gilt", "Golden Shore - Oak", "Golden Shore - Brass",
        /*  9 */ "Golden Shore - Gilt", "Stone Guardian of the West", "Stone Guardian of the East",
        /* 12 */ "Stone Guardian at Rest", "Stone Guardian in Prayer", "Ancient Beast Fossil",
        /* 15 */ "Clearing in the Pines", "Electric Sunburst", "Acoustic - Maple",
        /* 18 */ "Acoustic - Cherry", "Acoustic - Ash", "Electric Sapphire",
        /* 21 */ "Electric Ruby", "Golden Harp", "Twin Blades of the Moon",
        /* 24 */ "Silver Dragon",
    };
    static constexpr std::string_view veryRare[]{
        /*  0 */ "Mona Lisa", "West Gate Elder", "East Gate Elder",
        /*  3 */ "The Seated Elder", "Primeval Beast Skeleton", "Golden Dragon",
        /*  6 */ "Moonlit Steel", "Longneck Skeleton",
    };
    static_assert(std::size(common)==89 && std::size(uncommon)==37
               && std::size(rare)==25 && std::size(veryRare)==8);
    static constexpr std::span<const std::string_view> titles[]{common, uncommon, rare, veryRare};
    if (rarity>=std::size(titles) || frame>=titles[rarity].size()) return {};
    return titles[rarity][frame];
}
}
