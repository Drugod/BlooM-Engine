// SPDX-License-Identifier: GPL-3.0-or-later
// The ACS scripts of the prefab pieces in the engine (FASE 1.6, part 2, authorized by the project owner on
// 2026-12-03). Each copy of a piece with scripts is an ACS module of its own (FBehaviorContainer::
// LoadPrefabCopies); while its code runs (DLevelScript::RunScript), the numbers of the piece that the script uses
// (tags, line ids, thing ids, polyobjects, scripts) are those of the copy. The lookups of the level translate them
// here; with no copy running nothing changes.
#pragma once

#include <memory>
#include <vector>

namespace BloomProc
{
namespace Prefab
{
struct AcsCopy;
}

struct AcsPieceIds; // the numbers of one copy (proc_acs_pieces.cpp)

// the copy whose ACS code is running, or none
extern const AcsPieceIds* ActiveAcsPiece;

enum class AcsId
{
	Tag,
	Line,
	Tid,
	Poly,
	Script // numbers, and named scripts as the engine stores them (minus the index of the name)
};
int TranslateAcsId(AcsId kind, int value);
inline int PieceAcsId(AcsId kind, int value)
{
	return ActiveAcsPiece ? TranslateAcsId(kind, value) : value;
}

// the numbers of a copy for the engine (the names become name indices)
std::shared_ptr<const AcsPieceIds> MakeAcsPieceIds(const Prefab::AcsCopy& copy);
// the copy a script number of the module had in the piece, or the number itself
int AcsPieceScript(const AcsPieceIds& ids, int number, bool& found);

// the copies with scripts of a generated map, in the order of the map (proc_campaign.cpp)
std::vector<std::shared_ptr<const Prefab::AcsCopy>> CampaignAcsCopies(const char* mapname);
}
