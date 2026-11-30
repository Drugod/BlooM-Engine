// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "proc_combat.h"

namespace BloomProc
{
// DoomEd bindings from wadsrc/static/mapinfo/doomitems.txt. The Director reads
// the dimensions, budgets and capabilities without knowing native actor names.
inline CombatCatalog DoomCombatCatalog()
{
    return {{
        {3004,20,56,20,8,512,7,2,Ranged|Hitscan},
        {9,20,56,30,8,448,12,3,Ranged|Hitscan|Pressure},
        {3001,20,56,60,8,576,9,3,Ranged|Melee|Projectile},
        {3002,30,56,150,10,64,14,5,Melee|Fast|Pressure},
        {3006,16,56,100,8,320,10,4,Flying|Melee|Fast},
        {65,20,56,70,8,640,16,6,Ranged|Hitscan|Pressure},
        {3005,31,56,400,8,640,15,8,Ranged|Flying|Projectile|Durable},
        {66,20,56,300,10,704,18,9,Ranged|Fast|Projectile|Durable|Special},
        {71,31,56,400,8,512,18,10,Ranged|Flying|Support|Special}
    },{
        {2001,SupplyKind::Weapon,1,8,35}, {2049,SupplyKind::Ammo,1,20},
        {2012,SupplyKind::Health,0,25}, {2018,SupplyKind::Armor,0,100},
        {2023,SupplyKind::Special,0,0}
    },130,9024,229};
}
}
