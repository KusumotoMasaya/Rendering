#pragma once

static constexpr UINT MaxWallCountPerInterior = 4;
static constexpr UINT MaxCeilingCountPerInterior = 2;
static constexpr UINT MaxFloorCountPerInterior = 2;
static constexpr UINT InteriorTypeCount = 2;

struct Wall
{
	UINT textureBufferIndex;
};

struct Floor
{
	UINT textureBufferIndex;
};

struct Ceiling
{
	UINT textureBufferIndex;
};

struct Interior
{
	UINT wallCount;
	UINT floorCount;
	UINT ceilingCount;
	Wall walls[MaxWallCountPerInterior];
	Floor floors[MaxFloorCountPerInterior];
	Ceiling ceilings[MaxCeilingCountPerInterior];
};