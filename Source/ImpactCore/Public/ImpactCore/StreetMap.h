// Real buildings, streets, woods and water around a place, read from a square of an online map: Mapbox Vector Tile 2.1 with the
// layers of OpenMapTiles 3, https://openmaptiles.org/schema/. The data are OpenStreetMap's. Docs/STREETS.md tells more.
#pragma once

#include "ImpactCore/Air.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace impact
{
struct MapPoint
{
    double eastM = 0, northM = 0; // from the place in the middle
};
using MapRing = std::vector<MapPoint>;

struct MapBuilding
{
    std::vector<MapRing> rings; // the outline, anticlockwise seen from above, then yards inside it, clockwise
    double heightM = 5, fromM = 0; // above the ground
    MapPoint middle;
    double areaM2 = 0;
};

enum class RoadKind
{
    Motorway,
    Main,
    Street,
    Lane,
    Path,
    Rail
};
struct IMPACTCORE_API MapRoad
{
    MapRing line;
    RoadKind kind = RoadKind::Street;
    double widthM() const;
};

enum class AreaKind
{
    Water,
    Sea,
    Wood,
    Grass,
    Farmland,
    Sand,
    Rock,
    Ice
};
struct MapArea
{
    std::vector<MapRing> rings;
    AreaKind kind = AreaKind::Grass;
};

struct MapSquare
{
    int column = 0, row = 0;
};

struct IMPACTCORE_API StreetMap
{
    static constexpr int kZoom = 14; // the finest there is
    std::vector<MapBuilding> buildings;
    std::vector<MapRoad> roads;
    std::vector<MapArea> areas;

    // Adds what one square of the map shows, as seen from a place. False when it cannot be read, and then nothing is added.
    bool add(const std::uint8_t *bytes, std::size_t size, MapSquare square, double latitudeDeg, double longitudeDeg);
    // The squares that anything within so many metres is on.
    static std::vector<MapSquare> around(double latitudeDeg, double longitudeDeg, double radiusM);
};

// Cuts a shape with holes into triangles. Three numbers for each: points counted through all rings, one after the other.
IMPACTCORE_API std::vector<int> triangles(const std::vector<MapRing> &rings);
// The area inside a ring, positive when it runs anticlockwise.
IMPACTCORE_API double ringAreaM2(const MapRing &ring);
} // namespace impact
