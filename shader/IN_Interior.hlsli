#pragma once

static const uint MaxWallCountPerInterior = 4;
static const uint MaxCeilingCountPerInterior = 2;
static const uint MaxFloorCountPerInterior = 2;
static const uint InteriorTypeCount = 2;

struct Wall
{
    uint textureBufferIndex;
};

struct Ceiling
{
    uint textureBufferIndex;
};

struct Floor
{
    uint textureBufferIndex;
};

struct Interior
{
    uint wallCount;
    uint floorCount;
    uint ceilingCount;
    Wall walls[MaxWallCountPerInterior];
    Floor floors[MaxFloorCountPerInterior];
    Ceiling ceilings[MaxCeilingCountPerInterior];
};