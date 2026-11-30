// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from Grower_preprocess_grammar and Grower_grammatical_pass.
// Copyright (C) 2015-2017 Andrew Apted
// Copyright (C) 2020-2022 MsrSgtShooterPerson
// Upstream GPL-2.0-or-later, used under its GPLv3 option.
#include "grower.h"
#include "../proc_rng.h"
#include <algorithm>
#include <array>
#include <stdexcept>

namespace BloomProc::Obsidian
{
namespace
{
struct RuleSource
{
    std::string_view name;
    bool root;
    int weight, skip, skew;
    std::string_view rows, diagonals;
};
constexpr RuleSource Source[] = {
#include "rules.inc"
};

constexpr std::array<DetailCell,4> Corners{{{0,0},{1,0},{1,1},{0,1}}};
constexpr std::array<DetailCell,4> Directions{{{0,1},{1,0},{0,-1},{-1,0}}};
constexpr int Empty = 0, Disabled = -1;
struct Seed
{
    int first = Empty, second = Empty, corner = -1;
};
struct Pattern
{
    DetailCell at;
    char first, second;
    int corner;
};
struct Change
{
    Pattern input, output;
};
struct Rule
{
    const RuleSource* source;
    std::array<std::vector<Change>,8> orientations;
};

DetailCell Transform(DetailCell point,int mode)
{
    const auto [x,y] = point;
    return {((mode&1) ? -1 : 1)*((mode&4) ? y : x),
        ((mode&2) ? -1 : 1)*((mode&4) ? x : y)};
}

Pattern Transform(Pattern pattern,int mode)
{
    const auto [x,y] = pattern.at;
    const auto [ax,ay] = Transform(DetailCell{x,y},mode);
    const auto [bx,by] = Transform(DetailCell{x+1,y+1},mode);
    const DetailCell origin{std::min(ax,bx),std::min(ay,by)};
    if (pattern.corner >= 0)
    {
        const auto [dx,dy] = Corners[pattern.corner];
        const auto [cx,cy] = Transform(DetailCell{x+dx,y+dy},mode);
        const DetailCell corner{cx-origin.first,cy-origin.second};
        pattern.corner = int(std::find(Corners.begin(),Corners.end(),corner)-Corners.begin());
    }
    pattern.at = origin;
    return pattern;
}

const std::vector<Rule>& Rules()
{
    static const auto compiled = [] {
        auto split = [](std::string_view text) {
            std::vector<std::string_view> parts;
            while (!text.empty())
            {
                const auto end = text.find('|');
                parts.push_back(text.substr(0,end));
                if (end == std::string_view::npos) break;
                text.remove_prefix(end+1);
            }
            return parts;
        };
        std::vector<Rule> rules;
        for (const auto& source : Source)
        {
            Rule rule{&source,{}};
            const auto pairs = split(source.diagonals);
            auto diagonals = pairs.begin();
            auto parse = [&](DetailCell at,char symbol) {
                if (symbol != '/' && symbol != '%') return Pattern{at,symbol,symbol,-1};
                if (diagonals == pairs.end()) throw std::logic_error("Incomplete Obsidian diagonal.");
                const auto pair = *diagonals++;
                return Pattern{at,pair.at(0),pair.at(1),symbol == '/' ? 3 : 0};
            };
            const auto rows = split(source.rows);
            if (rows.empty() || rows.size()%2) throw std::logic_error("Invalid Obsidian rule rows.");
            const int height = int(rows.size()/2);
            for (int row = 0; row < height; ++row)
                for (int x = 0; x < int(rows[2*row].size()); ++x)
                {
                    const DetailCell at{x,height-row-1};
                    auto in = parse(at,rows[2*row][x]);
                    auto out = parse(at,rows[2*row+1][x]);
                    if (in.corner < 0) in.corner = out.corner;
                    if (out.corner < 0) out.corner = in.corner;
                    if (in.corner != out.corner) throw std::logic_error("Incompatible Obsidian diagonal.");
                    for (int mode = 0; mode < 8; ++mode)
                        rule.orientations[mode].push_back({Transform(in,mode),Transform(out,mode)});
                }
            rules.push_back(std::move(rule));
        }
        return rules;
    }();
    return compiled;
}

bool Matches(int seed,char in)
{
    switch (in)
    {
    case 'x': return true;
    case '#': return seed == Disabled;
    case '.': case '!': return seed == Empty;
    case '1': case '2': case '3': case 'r': case 'f': case 'o': return seed > 0;
    case 'c': return seed <= 0;
    default: return false;
    }
}

int Assign(int seed,char in,char out,const std::array<int,3>& areas,int newArea)
{
    if (in == out || ((in == '!' || in == '.') && (out == '.' || out == '!'))) return seed;
    switch (out)
    {
    case '.': return Empty;
    case '#': return Disabled;
    case '1': case '2': case '3': return areas[out-'1'];
    case 'A': return newArea;
    case 'R': return 1;
    default: return seed;
    }
}

bool Apply(const std::vector<Change>& changes, DetailCell origin, int newArea,
    const std::map<DetailCell,Seed>& grid, std::map<DetailCell,Seed>& result)
{
    std::array<int,3> areas{};
    auto location = [&](const Pattern& cell) { return DetailCell{origin.first+cell.at.first,origin.second+cell.at.second}; };
    auto values = [&](const Pattern& cell, const Seed& seed) {
        return cell.corner >= 0 && seed.corner == (cell.corner+2)%4 ?
            std::pair{seed.second,seed.first} : std::pair{seed.first,seed.second};
    };
    for (const auto& change : changes)
    {
        const auto& in = change.input;
        const auto at = location(in);
        if (std::abs(at.first) > 10 || std::abs(at.second) > 10) return false;
        const auto old = grid.find(at);
        const auto seed = old == grid.end() ? Seed{} : old->second;
        if (in.corner >= 0 && seed.corner >= 0 && (in.corner-seed.corner)%2) return false;
        const auto [first,second] = values(in,seed);
        auto bind = [&](int current,char symbol) {
            if (!Matches(current,symbol)) return false;
            if (symbol < '1' || symbol > '3') return true;
            auto& area = areas[symbol-'1'];
            if (!area)
            {
                if (std::find(areas.begin(),areas.end(),current) != areas.end()) return false;
                area = current;
            }
            return area == current;
        };
        if (!bind(first,in.first) || !bind(second,in.second)) return false;
    }

    result = grid;
    for (const auto& change : changes)
    {
        const auto& in = change.input;
        const auto& out = change.output;
        const auto at = location(in);
        auto old = grid.find(at);
        const auto seed = old == grid.end() ? Seed{} : old->second;
        const auto [first,second] = values(in,seed);
        if (in.first == out.first && in.second == out.second) continue;
        const int a = Assign(first,in.first,out.first,areas,newArea);
        const int b = Assign(second,in.second,out.second,areas,newArea);
        if (a == Empty && b == Empty) result.erase(at);
        else result[at] = {a,b,a == b ? -1 : out.corner};
    }
    return true;
}

int HalfArea(const std::map<DetailCell,Seed>& grid)
{
    int area = 0;
    for (const auto& [point,seed] : grid) area += int(seed.first > 0)+int(seed.second > 0);
    return area;
}

bool PassableFootprint(const std::map<DetailCell,Seed>& grid)
{
    auto occupied = [&](DetailCell point) {
        const auto cell = grid.find(point);
        return cell != grid.end() && (cell->second.first > 0 || cell->second.second > 0);
    };
    std::vector<DetailCell> pending;
    auto hasEdge = [](const Seed& seed,int edge) {
        auto touches = [&](int corner) { return edge == corner || edge == (corner+3)%4; };
        if (seed.corner < 0) return seed.first > 0;
        return (seed.first > 0 && touches(seed.corner)) ||
            (seed.second > 0 && touches((seed.corner+2)%4));
    };
    constexpr std::array edgeForDirection{2,1,0,3};
    int cells = 0;
    for (const auto& [point,seed] : grid)
        if (occupied(point)) { ++cells; if (pending.empty()) pending.push_back(point); }
    std::set<DetailCell> visited(pending.begin(),pending.end());
    for (size_t i = 0; i < pending.size(); ++i)
        for (size_t d = 0; d < Directions.size(); ++d)
        {
            const auto [dx,dy] = Directions[d];
            DetailCell next{pending[i].first+dx,pending[i].second+dy};
            const int edge = edgeForDirection[d];
            if (occupied(next) && !visited.contains(next) && hasEdge(grid.at(pending[i]),edge) &&
                hasEdge(grid.at(next),(edge+2)%4))
            {
                visited.insert(next);
                pending.push_back(next);
            }
        }
    return int(visited.size()) == cells && cells >= 8;
}

int Weight(const RuleSource& rule,uint64_t& random)
{
    const int skip = int(NextProceduralRandom(random)%100);
    if (skip < rule.skip) return 0;
    const int skew = rule.skew;
    const std::array weights{200/skew,400/(skew+1),200,100*(skew+1),200*skew};
    return rule.weight*weights[NextProceduralRandom(random)%weights.size()];
}
}

Growth Grow(uint64_t random,int steps)
{
    const auto& rules = Rules();
    std::map<DetailCell,Seed> grid, trial;
    Growth growth;
    for (int step = 0; step <= steps; ++step)
    {
        std::vector<std::pair<int,int>> weights;
        int total = 0;
        for (int i = 0; i < int(rules.size()); ++i)
            if (rules[i].source->root == (step == 0))
                if (const int weight = Weight(*rules[i].source,random); weight > 0)
                { weights.emplace_back(i,weight); total += weight; }
        std::vector<DetailCell> anchors;
        for (const auto& [point,seed] : grid)
            if (seed.first > 0 || seed.second > 0) anchors.push_back(point);
        const auto minimum = HalfArea(grid);
        for (int attempt = 0; total && attempt < 28; ++attempt)
        {
            int selected = int(NextProceduralRandom(random)%total);
            auto choice = weights.begin();
            while (selected >= choice->second) { selected -= choice->second; ++choice; }
            const auto& rule = rules[choice->first];
            total -= choice->second;
            weights.erase(choice);
            const int startMode = int(NextProceduralRandom(random)%8);
            bool matched = false;
            for (int i = 0; i < 8 && !matched; ++i)
            {
                const auto& changes = rule.orientations[(i+startMode)%8];
                const auto anchor = std::find_if(changes.begin(),changes.end(),[](const Change& change) {
                    return change.input.first == '1' || change.input.second == '1';
                });
                auto test = [&](DetailCell origin) {
                    if (!Apply(changes,origin,step+1,grid,trial)) return false;
                    const int area = HalfArea(trial);
                    if (area <= minimum || area > 82 || !PassableFootprint(trial)) return false;
                    grid.swap(trial);
                    growth.rules.push_back(rule.source->name);
                    return true;
                };
                if (!step) { matched = test({0,0}); continue; }
                if (anchor == changes.end() || anchors.empty()) continue;
                const auto offset = NextProceduralRandom(random)%anchors.size();
                for (size_t j = 0; j < anchors.size() && !matched; ++j)
                {
                    const auto at = anchors[(j+offset)%anchors.size()];
                    matched = test({at.first-anchor->input.at.first,at.second-anchor->input.at.second});
                }
            }
            if (matched) break;
        }
        if (grid.empty()) throw std::runtime_error("No applicable Obsidian root.");
    }
    for (const auto& [point,seed] : grid)
    {
        if (seed.first > 0) growth.seeds[point].push_back({seed.first,seed.corner});
        if (seed.corner >= 0 && seed.second > 0) growth.seeds[point].push_back({seed.second,(seed.corner+2)%4});
    }
    return growth;
}
}
