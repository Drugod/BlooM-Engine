// SPDX-License-Identifier: GPL-3.0-or-later
// FASE 1.6, part 2: see proc_acs_pieces.h.
#include "proc_acs_pieces.h"

#include "name.h"
#include "prefab/prefab_acs.h"

#include <unordered_map>

namespace BloomProc
{
struct AcsPieceIds
{
	std::unordered_map<int, int> tags, lines, tids, polys, scripts;
};

const AcsPieceIds* ActiveAcsPiece = nullptr;

namespace
{
int Find(const std::unordered_map<int, int>& map, int value)
{
	auto it = map.find(value);
	return it == map.end() ? value : it->second;
}
}

int TranslateAcsId(AcsId kind, int value)
{
	const AcsPieceIds& ids = *ActiveAcsPiece;
	switch (kind)
	{
	case AcsId::Tag: return Find(ids.tags, value);
	case AcsId::Line: return Find(ids.lines, value);
	case AcsId::Tid: return Find(ids.tids, value);
	case AcsId::Poly: return Find(ids.polys, value);
	case AcsId::Script: return Find(ids.scripts, value);
	}
	return value;
}

std::shared_ptr<const AcsPieceIds> MakeAcsPieceIds(const Prefab::AcsCopy& copy)
{
	auto ids = std::make_shared<AcsPieceIds>();
	ids->tags.insert(copy.tags.begin(), copy.tags.end());
	ids->lines.insert(copy.lines.begin(), copy.lines.end());
	ids->tids.insert(copy.tids.begin(), copy.tids.end());
	ids->polys.insert(copy.polys.begin(), copy.polys.end());
	ids->scripts.insert(copy.scripts.begin(), copy.scripts.end());
	// a named script is minus the index of its name (FBehavior::LoadScriptsDirectory); names ignore case
	for (const auto& [piece, name] : copy.names) ids->scripts[-FName(piece.c_str()).GetIndex()] = -FName(name.c_str()).GetIndex();
	return ids;
}

int AcsPieceScript(const AcsPieceIds& ids, int number, bool& found)
{
	auto it = ids.scripts.find(number);
	found = it != ids.scripts.end();
	return found ? it->second : number;
}
}
