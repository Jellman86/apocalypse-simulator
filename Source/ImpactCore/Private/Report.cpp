#include "ImpactCore/Report.h"

#include <cmath>
#include <cstdio>

namespace impact
{
namespace
{
std::string number(double value)
{
    if (!std::isfinite(value))
        return "null"; // JSON has no other word for it
    char text[32];
    std::snprintf(text, sizeof text, "%.6g", value);
    return text;
}

std::string quoted(const std::string &text)
{
    std::string out = "\"";
    for (char c : text)
    {
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out + '"';
}

class JsonObject
{
  public:
    void raw(const char *key, const std::string &value)
    {
        m_text += m_text.empty() ? "" : ", ";
        m_text += quoted(key) + ": " + value;
    }
    void add(const char *key, double value) { raw(key, number(value)); }
    void add(const char *key, const char *value) { raw(key, quoted(value)); }
    void flag(const char *key, bool value) { raw(key, value ? "true" : "false"); }
    void add(const char *key, const Range &range)
    {
        raw(key, "[" + number(range.low) + ", " + number(range.best) + ", " + number(range.high) + "]");
    }
    std::string str() const { return "{" + m_text + "}"; }

  private:
    std::string m_text;
};
} // namespace

std::vector<double> logDistances(double fromM, double toM, int count)
{
    std::vector<double> out;
    for (int i = 0; i < count; ++i)
        out.push_back(count == 1 ? fromM : fromM * std::pow(toM / fromM, static_cast<double>(i) / (count - 1)));
    return out;
}

std::string toJson(const Simulation &simulation, const std::vector<double> &distancesM, const Site *site)
{
    const Scenario &s = simulation.scenario();
    const Summary &m = simulation.summary();

    JsonObject input;
    input.add("diameter_m", s.diameterM);
    input.add("density_kg_m3", s.densityKgM3);
    input.add("speed_m_s", s.speedMps);
    input.add("angle_deg", s.angleDeg);
    input.add("target_density_kg_m3", s.targetDensityKgM3);
    input.add("water_depth_m", s.waterDepthM);
    input.add("strength_pa", m.strengthPa);
    if (site)
    {
        input.add("latitude_deg", site->latitudeDeg);
        input.add("longitude_deg", site->longitudeDeg);
        input.add("heading_deg", site->headingDeg);
    }

    // Quantities the model does not cover are null, never zero.
    const bool crater = m.outcome == Outcome::Crater;
    const auto optional = [](JsonObject &object, const char *key, bool present, const auto &value) {
        if (present)
            object.add(key, value);
        else
            object.raw(key, "null");
    };

    JsonObject result;
    result.add("outcome", toString(m.outcome));
    result.add("mass_kg", m.massKg);
    result.add("entry_energy_j", m.entryEnergyJ);
    result.add("entry_energy_mt", m.entryEnergyMt);
    result.add("recurrence_years", m.recurrenceYears);
    optional(result, "breakup_altitude_m", m.breaksUp, m.breakupAltitudeM);
    optional(result, "burst_altitude_m", !crater, m.burstAltitudeM);
    result.add("blast_altitude_m", m.blastAltitudeM);
    result.flag("blast_simulated", simulation.simulatedBlast() != nullptr); // the rest of this comes from formulas
    result.add("blast_to_the_side", simulation.blast().side);
    result.add("blast_behind", simulation.blast().back);
    result.add("blast_ahead", simulation.blast().front);
    result.add("final_speed_m_s", m.finalSpeedMps);
    optional(result, "surface_energy_j", crater, m.surfaceEnergyJ);
    optional(result, "ground_energy_j", crater, m.groundEnergyJ);
    optional(result, "transient_crater_diameter_m", crater, m.transientDiameterM);
    optional(result, "crater_diameter_m", crater, m.craterDiameterM);
    optional(result, "crater_depth_m", crater, m.craterDepthM);
    optional(result, "rim_height_m", crater, m.rimHeightM);
    optional(result, "melt_volume_m3", crater, m.meltVolumeM3);
    result.flag("complex_crater", m.complexCrater);
    result.flag("crater_field", m.craterField);
    optional(result, "fireball_radius_m", crater, m.fireballRadiusM);
    optional(result, "seismic_magnitude", m.hasSeismic, m.seismicMagnitude);
    result.add("most_air_warming_k", m.mostAirWarmingK);
    const bool sky = simulation.sky() != nullptr;

    std::string effects;
    for (double distance : distancesM)
    {
        const Effects e = simulation.effectsAt(distance, site ? site->bearing : Simulation::Bearing());
        JsonObject row;
        row.add("distance_m", e.distanceM);
        row.flag("inside_crater", e.insideCrater);
        row.add("overpressure_pa", e.overpressurePa);
        row.add("wind_m_s", e.windMps);
        row.add("blast_arrival_s", e.blastArrivalSeconds);
        row.add("blast_damage", e.blastDamage);
        optional(row, "thermal_exposure_j_m2", crater, e.thermalExposureJm2);
        row.add("thermal_damage", e.thermalDamage);
        optional(row, "seismic_arrival_s", m.hasSeismic, e.seismicArrivalSeconds);
        optional(row, "effective_magnitude", m.hasSeismic, e.effectiveMagnitude);
        optional(row, "shaking_intensity", m.hasSeismic, e.shakingIntensity);
        optional(row, "ground_acceleration_m_s2", m.hasSeismic, e.groundAccelerationMps2);
        optional(row, "ground_speed_m_s", m.hasSeismic, e.groundSpeedMps);
        row.add("shaking", e.shaking);
        row.add("ejecta_thickness_m", e.ejectaThicknessM);
        optional(row, "ejecta_arrival_s", e.ejectaThicknessM > 0, e.ejectaArrivalSeconds);
        // From debris falling back through the air. The warmth of the blast and the fireball is not counted.
        optional(row, "most_air_warming_k", sky, e.airWarmingK);
        optional(row, "most_air_warming_after_s", sky, e.airWarmestSeconds);
        optional(row, "sky_heat_flux_w_m2", sky, e.skyFluxWm2);
        optional(row, "sky_heat_flux_after_s", sky, e.skyFluxSeconds);
        optional(row, "sky_heat_first_day_j_m2", sky, e.skyHeatJm2);
        effects += (effects.empty() ? "\n    " : ",\n    ") + row.str();
    }

    std::string notes;
    for (const std::string &note : m.notes)
        notes += (notes.empty() ? "\n    " : ",\n    ") + quoted(note);

    return "{\n  \"ranges\": \"[low, best, high]\",\n  \"input\": " + input.str() + ",\n  \"result\": " + result.str() +
           ",\n  \"effects\": [" + effects + "\n  ],\n  \"notes\": [" + notes + "\n  ]\n}\n";
}

std::string effectsCsv(const Simulation &simulation, const std::vector<double> &distancesM)
{
    const Summary &m = simulation.summary();
    const bool crater = m.outcome == Outcome::Crater;
    std::string out = "distance_m,overpressure_pa,wind_m_s,blast_arrival_s,thermal_low_j_m2,thermal_best_j_m2,"
                      "thermal_high_j_m2,effective_magnitude,shaking_intensity,ground_acceleration_m_s2,ground_speed_m_s,seismic_arrival_s,ejecta_thickness_m,ejecta_arrival_s,"
                      "most_air_warming_k,most_air_warming_after_s,sky_heat_flux_w_m2,sky_heat_flux_after_s,sky_heat_first_day_j_m2\n";
    // Blank cells mean "not modelled", as opposed to zero.
    const auto cell = [&out](bool present, double value) { out += "," + (present ? number(value) : std::string()); };
    for (double distance : distancesM)
    {
        const Effects e = simulation.effectsAt(distance);
        out += number(e.distanceM);
        cell(true, e.overpressurePa);
        cell(true, e.windMps);
        cell(true, e.blastArrivalSeconds);
        cell(crater, e.thermalExposureJm2.low);
        cell(crater, e.thermalExposureJm2.best);
        cell(crater, e.thermalExposureJm2.high);
        cell(m.hasSeismic, e.effectiveMagnitude);
        cell(m.hasSeismic, e.shakingIntensity);
        cell(m.hasSeismic, e.groundAccelerationMps2);
        cell(m.hasSeismic, e.groundSpeedMps);
        cell(m.hasSeismic, e.seismicArrivalSeconds);
        cell(true, e.ejectaThicknessM);
        cell(e.ejectaThicknessM > 0, e.ejectaArrivalSeconds);
        const bool sky = simulation.sky() != nullptr;
        cell(sky, e.airWarmingK);
        cell(sky, e.airWarmestSeconds);
        cell(sky, e.skyFluxWm2);
        cell(sky, e.skyFluxSeconds);
        cell(sky, e.skyHeatJm2);
        out += "\n";
    }
    return out;
}

std::string toJson(const Strike &strike, const Strike::Reach &reach, double latitudeDeg, double longitudeDeg)
{
    const auto list = [](const std::vector<std::string> &items) {
        std::string out = "[";
        for (const std::string &item : items)
            out += (out.size() > 1 ? ", " : "") + item;
        return out + "]";
    };
    JsonObject all;
    all.add("weapons", static_cast<double>(strike.bursts().size()));
    all.add("yield_mt", strike.yieldMt());
    JsonObject toll;
    toll.add("within_1_psi", reach.toll.exposed);
    toll.add("killed_at_night", reach.toll.killed);
    toll.add("killed_on_a_sunny_afternoon", reach.toll.killedByDay);
    toll.add("injured_by_blast", reach.toll.injured);
    all.raw("people_harmed_on_the_first_day_without_fallout_and_fires", toll.str());
    std::vector<std::string> rings;
    for (const StrikeRing &r : reach.rings)
    {
        JsonObject ring;
        ring.add("name", r.zone.name);
        ring.add("limit", r.zone.limit);
        ring.add("kind", toString(r.zone.kind));
        ring.add("furthest_m", r.zone.radiusM);
        ring.add("seconds_after_burst", r.zone.seconds);
        ring.add("people_inside", r.people);
        ring.add("share_killed_at_night", r.share);
        ring.add("share_killed_on_a_sunny_afternoon", r.shareByDay);
        rings.push_back(ring.str());
    }
    all.raw("reach", list(rings));
    std::vector<std::string> fallout;
    for (const StrikeFallout &f : reach.fallout)
    {
        JsonObject level;
        level.add("name", f.name);
        level.add("dose_gy_first_24_h_outdoors", f.doseGy);
        level.add("furthest_m", f.reachM);
        level.add("people_inside", f.people);
        fallout.push_back(level.str());
    }
    all.raw("fallout", list(fallout));

    const StrikeHere at = strike.at(latitudeDeg, longitudeDeg);
    JsonObject here;
    here.add("latitude_deg", latitudeDeg);
    here.add("longitude_deg", longitudeDeg);
    here.add("nearest_burst_m", at.nearestM);
    if (at.blastFrom >= 0)
    {
        JsonObject blast;
        blast.add("overpressure_pa", at.blast.overpressurePa);
        blast.add("wind_m_s", at.blast.windMps);
        blast.add("arrival_s", at.blastSeconds);
        blast.add("damage", at.blast.damage);
        here.raw("blast", blast.str());
    }
    if (at.heatFrom >= 0)
    {
        JsonObject heat;
        heat.add("exposure_j_m2", at.heat.exposureJm2);
        heat.add("burn", toString(at.heat.burn));
        here.raw("heat", heat.str());
    }
    here.add("radiation_first_minute_gy", at.promptGy);
    if (!at.fallout.empty())
    {
        JsonObject dose;
        dose.add("arrival_s", at.falloutSeconds);
        dose.add("outdoors_first_24_h_gy", at.falloutGy(0, 86400));
        dose.add("outdoors_first_week_gy", at.falloutGy(0, 7 * 86400));
        dose.add("outdoors_first_year_gy", at.falloutGy(0, 365 * 86400.0));
        here.raw("fallout", dose.str());
    }
    all.raw("your_location", here.str());
    return all.str() + "\n";
}

std::string burstsCsv(const Strike &strike)
{
    std::string out = "place,latitude_deg,longitude_deg,yield_kt,burst_height_m,time_s\n";
    for (const Burst &b : strike.bursts())
        out += quoted(b.place) + "," + number(b.latitudeDeg) + "," + number(b.longitudeDeg) + "," + number(b.weapon.yieldKt) + "," + number(b.weapon.burstHeightM) + "," + number(b.seconds) + "\n";
    return out;
}

std::string toJson(const Quake &quake, const Quake::Reach &reach, const Countries *countries, double latitudeDeg, double longitudeDeg)
{
    const QuakeScenario &s = quake.scenario();
    JsonObject all, start, fault, deaths, here;
    start.add("latitude_deg", quake.latitudeDeg()), start.add("longitude_deg", quake.longitudeDeg()), start.add("depth_m", quake.depthM());
    all.raw("starts_at", start.str());
    all.add("magnitude", s.magnitude), all.add("moment_n_m", quake.momentNm()), all.add("energy_of_the_waves_j", quake.energyJ());
    fault.add("kind", toString(s.kind)), fault.flag("follows_a_known_plate", quake.onKnownPlate());
    fault.add("length_m", quake.lengthM()), fault.add("width_m", quake.widthM()), fault.add("average_slip_m", quake.slipM()), fault.add("greatest_slip_m", quake.mostSlipM()), fault.add("breaks_for_s", quake.seconds());
    all.raw("fault", fault.str());
    deaths.add("killed", reach.deaths.killed), deaths.add("people_shaken_at_intensity_6_or_more", reach.deaths.shaken);
    all.raw("deaths_from_shaking_only", deaths.str());
    std::string rings;
    for (const StrikeRing &r : reach.rings)
    {
        JsonObject ring;
        ring.add("name", r.zone.name), ring.add("limit", r.zone.limit), ring.add("furthest_from_the_fault_m", r.zone.radiusM);
        ring.add("people_inside", r.people), ring.add("share_killed", r.share);
        rings += (rings.empty() ? "" : ", ") + ring.str();
    }
    all.raw("reach", "[" + rings + "]");
    all.add("aftershocks_within_one_magnitude_in_30_days", aftershocks(s.magnitude, s.magnitude - 1, 0, 30 * 86400.0));

    const QuakeHere at = quake.at(latitudeDeg, longitudeDeg);
    here.add("latitude_deg", latitudeDeg), here.add("longitude_deg", longitudeDeg);
    here.add("distance_to_the_fault_m", at.faultM), here.add("intensity_of_12", at.intensity), here.add("damage", shakingText(at.intensity.best));
    here.add("first_waves_s", at.firstSeconds), here.add("strong_waves_s", at.strongSeconds), here.add("strong_shaking_ends_s", at.endSeconds);
    here.add("ground_moves_east_m", at.moved.eastM), here.add("ground_moves_north_m", at.moved.northM), here.add("ground_rises_m", at.moved.upM);
    if (const Countries::Country *country = countries ? countries->at(latitudeDeg, longitudeDeg) : nullptr)
        here.add("share_killed", quake.killed(*country, at.faultM));
    all.raw("your_location", here.str());
    return all.str() + "\n";
}

std::string shakingCsv(const Quake &quake, const std::vector<double> &distancesM)
{
    std::string out = "distance_to_the_fault_m,intensity_low,intensity_best,intensity_high\n";
    for (const double distance : distancesM)
    {
        const Range v = quake.intensity(distance);
        out += number(distance) + "," + number(v.low) + "," + number(v.best) + "," + number(v.high) + "\n";
    }
    return out;
}

std::string patchesCsv(const Quake &quake)
{
    std::string out = "latitude_deg,longitude_deg,depth_m,strike_deg,dip_deg,length_m,width_m,slip_m,breaks_at_s\n";
    for (const FaultPatch &p : quake.patches())
        out += number(p.middle.latitudeDeg) + "," + number(p.middle.longitudeDeg) + "," + number(p.depthM) + "," + number(p.strikeDeg) + "," + number(p.dipDeg) + "," + number(p.lengthM) + "," + number(p.widthM) + "," + number(p.slipM) + "," + number(p.seconds) + "\n";
    return out;
}

std::string toJson(const Star &star, double latitudeDeg, double longitudeDeg)
{
    const StarScenario &s = star.scenario();
    JsonObject all, over, world, here;
    all.add("kind", toString(s.kind)), all.add("distance_light_years", s.distanceLy), all.add("energy_of_the_rays_j", s.raysJ), all.add("rays_last_s", s.seconds), all.add("day_of_the_year", s.day);
    over.add("latitude_deg", star.latitudeDeg()), over.add("longitude_deg", star.longitudeDeg());
    all.raw("stands_overhead_at", over.str());
    all.add("rays_that_reach_the_earth_j_m2", star.raysJm2());
    if (const std::optional<double> magnitude = star.magnitude())
        all.add("magnitude_at_its_brightest", *magnitude), all.add("as_bright_as_full_moons", *star.fullMoons());
    if (const double years = star.yearsBetween(); years > 0)
        all.add("years_between_events_this_near_or_nearer", years);
    world.add("ozone_lost_at_worst", star.worstOfWorld()), world.add("ozone_lost_in_the_worst_place", star.worstAnywhere()), world.add("years_until_all_but_a_hundredth_is_back", star.recoveredSeconds() / kYearS);
    all.raw("world", world.str());
    const StarHere at = star.at(latitudeDeg, longitudeDeg);
    here.add("latitude_deg", latitudeDeg), here.add("longitude_deg", longitudeDeg), here.flag("star_above_the_horizon", at.height > 0);
    here.add("rays_j_m2", at.raysJm2), here.add("ultraviolet_flash_j_m2", at.flashJm2);
    here.add("ozone_lost_at_worst", at.mostLost), here.add("ozone_lost_at_worst_after_s", at.mostLostSeconds);
    here.add("strongest_uv_index", at.worst.index), here.add("usual_uv_index_on_that_day", at.worst.usualIndex), here.add("strongest_uv_index_after_s", at.worst.seconds);
    here.add("days_over_uv_index_11_in_ten_years", at.daysOver), here.add("such_days_without_the_star", at.usualDaysOver);
    all.raw("your_location", here.str());
    return all.str() + "\n";
}

std::string monthsCsv(const Star &star, double latitudeDeg, double longitudeDeg)
{
    std::string out = "month,ozone_lost_worldwide,ozone_lost_here,noon_uv_index_here,noon_uv_index_without_the_star\n";
    for (int month = 0; month <= 12 * 12; ++month)
    {
        const double seconds = month * kMonthS;
        const Sunburn sun = star.sun(latitudeDeg, longitudeDeg, seconds);
        out += number(month) + "," + number(star.worldLost(seconds)) + "," + number(sun.lost) + "," + number(sun.index) + "," + number(sun.usualIndex) + "\n";
    }
    return out;
}

std::string toJson(const SolarStorm &storm, double latitudeDeg, double longitudeDeg)
{
    const SolarScenario &s = storm.scenario();
    JsonObject all, flare, cloud, field, here;
    all.add("day_of_the_year", s.day), all.add("hour_utc", s.hour), all.add("earths_field_against_today", s.shield);
    flare.add("class_x", s.flareX), flare.add("x_rays_w_m2", s.flareX * 1e-4), flare.add("radio_out_for_s", storm.radioSeconds());
    all.raw("flare", flare.str());
    cloud.add("speed_at_the_sun_m_s", s.cloudKmS * 1000), cloud.add("southward_field_nt", s.southNt), cloud.add("arrives_after_s", storm.arrivalSeconds());
    cloud.add("speed_at_the_earth_m_s", storm.arrivalKmS() * 1000), cloud.add("passes_in_s", storm.passingSeconds());
    all.raw("cloud", cloud.str());
    field.add("dst_index_nt", storm.strongestNt()), field.add("strongest_after_s", storm.strongestSeconds()), field.add("lights_overhead_down_to_magnetic_latitude_deg", storm.lightsEdge(storm.strongestNt().best));
    all.raw("storm", field.str());
    const SolarHere at = storm.at(latitudeDeg, longitudeDeg);
    here.add("latitude_deg", latitudeDeg), here.add("longitude_deg", longitudeDeg), here.add("magnetic_latitude_deg", at.magneticDeg);
    here.add("radio_out_up_to_mhz", at.radioMHz), here.add("lights_above_the_horizon_deg", at.lightsDeg), here.add("lights_and_dark_for_s", at.lightsSeconds), here.add("highest_while_dark_deg", at.seenDeg), here.add("best_seen_after_s", at.seenBest), here.add("power_lines_v_per_km", at.voltsPerKm);
    all.raw("your_location", here.str());
    return all.str() + "\n";
}

std::string hoursCsv(const SolarStorm &storm, double latitudeDeg, double longitudeDeg)
{
    std::string out = "hour,dst_index_nt,lights_overhead_down_to_magnetic_latitude_deg,lights_above_the_horizon_deg,dark_here,radio_out_up_to_mhz\n";
    for (int hour = 0; hour * 3600.0 <= storm.endSeconds(); ++hour)
    {
        const double seconds = hour * 3600.0, strength = storm.strengthNt(seconds);
        out += number(hour) + "," + number(strength) + "," + number(storm.lightsEdge(strength)) + "," + number(storm.lightsDeg(latitudeDeg, longitudeDeg, strength)) + "," + (storm.darkEnough(latitudeDeg, longitudeDeg, seconds) ? "1," : "0,") + number(storm.radioMHz(latitudeDeg, longitudeDeg, seconds)) + "\n";
    }
    return out;
}

std::string toJson(const StarPass &pass, double latitudeDeg, double longitudeDeg)
{
    const PassingStar &s = pass.passage().star();
    const StarFacts looks = starOf(s);
    JsonObject all, visitor, orbit, here;
    visitor.add("mass_suns", s.massSuns), visitor.add("speed_far_away_m_s", s.speedKmS * 1000), visitor.add("closest_to_the_sun_au", s.closestAu), visitor.add("closest_on_day_since_noon_1_january_2000", s.day);
    visitor.add("comes_from_ecliptic_longitude_deg", s.fromLongitudeDeg), visitor.add("comes_from_ecliptic_latitude_deg", s.fromLatitudeDeg), visitor.add("turned_around_that_direction_deg", s.turnDeg);
    visitor.flag("shines", looks.light > 0);
    if (looks.light > 0)
        visitor.add("light_suns", looks.light), visitor.add("radius_suns", looks.radiusSuns), visitor.add("surface_k", looks.kelvin);
    all.raw("visitor", visitor.str());
    const char *fates[] = {"with the Sun", "with the other star", "alone", "burnt"};
    all.add("the_earth_ends", fates[static_cast<int>(pass.fate())]);
    if (pass.leftDays() >= 0)
        all.add("leaves_the_sun_after_years", (pass.leftDays() - pass.passage().closestDays()) / 365.25);
    if (const OrbitShape &o = pass.orbit(); o.closed && pass.fate() != Fate::Alone && pass.fate() != Fate::Burnt)
        orbit.add("closest_au", o.closestAu), orbit.add("farthest_au", o.farthestAu), orbit.add("year_in_todays_years", o.years), all.raw("orbit_in_the_end", orbit.str());
    all.flag("keeps_the_moon", pass.keepsMoon());
    here.add("latitude_deg", latitudeDeg), here.add("longitude_deg", longitudeDeg);
    all.raw("your_location", here.str());
    return all.str() + "\n";
}

std::string monthsCsv(const StarPass &pass, double latitudeDeg, double longitudeDeg)
{
    std::string out = "years_since_the_star_was_closest,sun_au,star_au,sunlight_against_today,starlight_against_sunlight_today,world_c,frozen_share_of_the_sea,here_c,here_usually_c\n";
    for (double days = 0; days <= pass.lastDays(); days += 365.25 / 12)
    {
        const StarPass::Moment m = pass.at(days);
        for (const double v : {(days - pass.passage().closestDays()) / 365.25, m.sunAu, m.starAu, m.sun.share, m.star.share, m.world, m.frozenSea, pass.celsius(latitudeDeg, longitudeDeg, days)})
            out += number(v) + ",";
        out += number(pass.usual(latitudeDeg, longitudeDeg, days)) + "\n";
    }
    return out;
}

std::string toJson(const SunYears &years, double latitudeDeg, double longitudeDeg)
{
    const SunChange &c = years.change();
    JsonObject all, world, here;
    all.add("sunlight_in_the_end_against_today", c.share), all.add("changes_over_years", c.years), all.add("begins_on_day_of_the_year", c.day);
    world.add("usually_c", years.usualWorld());
    here.add("latitude_deg", latitudeDeg), here.add("longitude_deg", longitudeDeg);
    const std::pair<const char *, double> times[] = {{"after_a_week_c", 7}, {"after_a_month_c", 30}, {"after_a_year_c", 365.25}, {"after_10_years_c", 3652.5}, {"in_the_end_c", years.lastDays()}};
    for (const auto &[name, days] : times)
        if (days <= years.lastDays())
            world.add(name, years.world(days)), here.add(name, years.celsius(latitudeDeg, longitudeDeg, days));
    world.add("frozen_share_of_the_sea_in_the_end", years.frozenSea(years.lastDays()));
    here.add("ice_on_the_sea_in_the_end_m", years.iceM(latitudeDeg, longitudeDeg, years.lastDays()));
    if (const double first = years.firstDay(latitudeDeg, longitudeDeg, 0, true); first >= 0)
        here.add("first_below_freezing_after_days", first);
    all.raw("world", world.str()), all.raw("your_location", here.str());
    return all.str() + "\n";
}

std::string monthsCsv(const SunYears &years, double latitudeDeg, double longitudeDeg)
{
    std::string out = "years,sunlight_against_today,world_c,frozen_share_of_the_sea,here_c,here_usually_c\n";
    for (double days = 0; days <= years.lastDays(); days += 365.25 / 12)
    {
        for (const double v : {days / 365.25, years.share(days), years.world(days), years.frozenSea(days), years.celsius(latitudeDeg, longitudeDeg, days)})
            out += number(v) + ",";
        out += number(years.usual(latitudeDeg, longitudeDeg, days)) + "\n";
    }
    return out;
}

std::string toJson(const StillEarth &earth, const Slowing &slowing, const People *people, double latitudeDeg, double longitudeDeg)
{
    JsonObject all, world, lives, here;
    const double turning = slowing.turning;
    all.add("slows_down_over_years", slowing.sudden ? 0.0 : slowing.years), all.add("turns_in_the_end_at_this_share_of_todays_speed", turning), all.add("day_in_the_end_hours", StillEarth::dayHours(turning));
    const StillEarth::Whole w = earth.world(turning);
    world.add("land_share", w.landShare), world.add("land_share_today", earth.world(1).landShare), world.add("land_flooded_m2", w.floodedKm2 * 1e6), world.add("sea_floor_dried_m2", w.driedKm2 * 1e6);
    world.add("sea_rises_at_most_m", w.highestRiseM), world.add("sea_falls_at_most_m", -w.deepestFallM), world.add("air_pressure_at_the_sea_pa", w.airAtSeaKPa * 1000);
    all.raw("world_in_the_end", world.str());
    if (people)
    {
        const StillEarth::Lives l = earth.lives(*people, turning);
        lives.add("live_where_the_sea_will_be", l.drowned), lives.add("get_thinner_air_than_in_the_highest_town", l.noAir);
        all.raw("people", lives.str());
    }
    const StillEarth::Spot s = earth.at(latitudeDeg, longitudeDeg, turning, true);
    here.add("latitude_deg", latitudeDeg), here.add("longitude_deg", longitudeDeg), here.add("ground_above_the_sea_of_today_m", s.groundM), here.add("ground_above_the_new_sea_m", s.aboveSeaM);
    here.flag("under_the_sea", s.water), here.add("air_pressure_pa", s.airKPa * 1000), here.add("heavier_by_a_share_of", s.heavier);
    if (const std::optional<double> when = earth.changesAt(latitudeDeg, longitudeDeg, true); when && slowing.secondsAt(*when) >= 0)
        here.add("sea_comes_or_goes_after_years", slowing.secondsAt(*when) / kYearS), here.add("day_then_hours", StillEarth::dayHours(*when));
    all.raw("your_location", here.str());
    return all.str() + "\n";
}

std::string toJson(const SuddenStop &stop, const SuddenStop::Toll *toll, double turning, double latitudeDeg, double longitudeDeg)
{
    JsonObject all, world, people, here;
    const SuddenStop::Progress p = stop.progress();
    all.add("hours_simulated", p.seconds / 3600), all.add("turns_on_at_this_share_of_todays_speed", turning);
    double most = 0, when = 0;
    for (double t = 1800; t <= p.seconds; t += 1800)
        if (const double wet = stop.whole(t).landWet; wet > most)
            most = wet, when = t;
    const SuddenStop::Whole start = stop.whole(0), end = stop.whole(p.seconds);
    world.add("land_under_water_at_most_share", most), world.add("that_is_after_hours", when / 3600), world.add("land_under_water_in_the_end_share", end.landWet);
    world.add("sea_energy_of_motion_at_the_start_j", start.seaMovingJ), world.add("air_energy_of_motion_at_the_start_j", start.airMovingJ);
    world.add("sea_warmed_by_friction_k", end.seaWarmerC), world.add("air_warmed_by_friction_k", end.airWarmerC);
    all.raw("world", world.str());
    if (toll)
    {
        people.add("go_on_faster_than_30_m_per_s_when_the_ground_stops", toll->thrown), people.add("live_where_the_sea_comes", toll->flooded), people.add("live_elsewhere_in_wind_above_135_m_per_s", toll->blown);
        all.raw("people", people.str());
    }
    const SuddenStop::Story s = stop.story(latitudeDeg, longitudeDeg);
    here.add("latitude_deg", latitudeDeg), here.add("longitude_deg", longitudeDeg), here.add("ground_above_the_sea_of_today_m", stop.at(latitudeDeg, longitudeDeg, 0).groundM);
    here.add("speed_the_ground_loses_m_per_s", SuddenStop::groundSpeedMps(latitudeDeg, turning));
    if (s.comesS >= 0)
        here.add("sea_comes_after_hours", s.comesS / 3600);
    here.add("water_at_its_deepest_m", s.deepestM);
    if (s.leavesS >= 0)
        here.add("water_gone_after_hours", s.leavesS / 3600);
    here.add("strongest_wind_m_per_s", s.strongestMps);
    all.raw("your_location", here.str());
    return all.str() + "\n";
}

std::string hoursCsv(const SuddenStop &stop, double latitudeDeg, double longitudeDeg)
{
    std::string out = "hours,water_here_m,water_here_east_m_per_s,water_here_north_m_per_s,wind_here_east_m_per_s,wind_here_north_m_per_s,land_under_water_share\n";
    const double until = stop.progress().seconds;
    // Every five minutes for the first six hours, then every half hour.
    for (double t = 0; t <= until; t += t < 6 * 3600 ? 300 : 1800)
    {
        const SuddenStop::Here h = stop.at(latitudeDeg, longitudeDeg, t);
        for (const double v : {t / 3600, h.waterM, h.waterEastMps, h.waterNorthMps, h.nearGround * h.windEastMps, h.nearGround * h.windNorthMps})
            out += number(v) + ",";
        out += number(stop.whole(t).landWet) + "\n";
    }
    return out;
}

std::string toJson(const Tides &tides, const Tides::Toll *toll, double latitudeDeg, double longitudeDeg)
{
    JsonObject all, moon, world, people, here;
    const NearMoon &m = tides.moon();
    const Tides::Progress p = tides.progress();
    all.add("days_simulated", p.seconds / 86400);
    moon.add("distance_in_the_end_m", m.distanceM), moon.add("comes_in_days", m.comesDays), moon.add("once_round_hours", NearMoon::monthS(m.distanceM) / 3600);
    moon.add("width_in_the_sky_deg", NearMoon::widthDeg(m.distanceM)), moon.add("light_of_a_full_moon_against_today", NearMoon::brighter(m.distanceM));
    if (const double passes = m.passesS(); std::abs(passes) < 1e8)
        moon.add("in_the_south_again_after_hours", std::abs(passes) / 3600), moon.flag("rises_in_the_west", passes < 0);
    moon.add("ground_rises_and_falls_by_m", NearMoon::rockM(m.distanceM)), moon.add("level_of_a_sea_in_balance_highest_m", NearMoon::pull(m.distanceM).highM), moon.add("level_of_a_sea_in_balance_lowest_m", NearMoon::pull(m.distanceM).lowM);
    all.raw("moon", moon.str());
    if (const auto worst = tides.extremes())
    {
        if (toll)
            world.add("land_under_water_at_some_time_share", toll->land);
        world.add("work_of_the_moon_on_the_sea_w", worst->watts()), world.add("taken_from_the_turning_of_the_earth_w", worst->spinWatts), world.add("given_to_the_moon_on_its_path_w", worst->moonWatts);
        const Tides::Braking b = Tides::braking(*worst, m.distanceM);
        if (b.known)
            world.add("day_longer_after_a_year_s", b.dayLongerS), world.add("moon_farther_after_a_year_m", b.moonAwayM);
        world.add("sea_warmer_after_a_year_if_no_heat_got_away_c", b.seaWarmerC);
    }
    all.raw("world", world.str());
    if (toll)
        people.add("live_where_the_water_gets_2_m_deep", toll->flooded), people.add("live_where_it_gets_1_m_deep", toll->wet), all.raw("people", people.str());
    const Tides::Story s = tides.story(latitudeDeg, longitudeDeg);
    here.add("latitude_deg", latitudeDeg), here.add("longitude_deg", longitudeDeg), here.add("ground_above_the_sea_of_today_m", tides.at(latitudeDeg, longitudeDeg, 0).groundM);
    if (s.comesS >= 0)
        here.add("sea_comes_after_hours", s.comesS / 3600), here.add("water_at_its_deepest_m", s.deepestM), here.add("deepest_after_hours", s.deepestS / 3600), here.add("comes_times", s.floods), here.add("under_water_share_of_the_time", s.under);
    if (s.highestM > s.lowestM)
        here.add("nearest_sea_at_its_highest_m", s.highestM), here.add("nearest_sea_at_its_lowest_m", s.lowestM);
    all.raw("your_location", here.str());
    return all.str() + "\n";
}

std::string hoursCsv(const Tides &tides, double latitudeDeg, double longitudeDeg)
{
    std::string out = "hours,moon_distance_m,moon_overhead_latitude_deg,moon_overhead_longitude_deg,nearest_sea_above_today_m,water_here_m,water_here_east_m_per_s,water_here_north_m_per_s,land_under_water_share\n";
    const double until = tides.progress().seconds;
    for (double t = 0; t <= until; t += 1800)
    {
        const Tides::Here h = tides.at(latitudeDeg, longitudeDeg, t);
        const NearMoon::Overhead o = tides.moon().moon(t);
        for (const double v : {t / 3600, tides.moon().distance(t), o.latitudeDeg, o.longitudeDeg})
            out += number(v) + ",";
        out += (h.wet ? number(h.seaM) : std::string()) + ","; // blank where no sea is near
        for (const double v : {h.waterM, h.eastMps, h.northMps})
            out += number(v) + ",";
        out += number(tides.whole(t).landWet) + "\n";
    }
    return out;
}

std::string yearsCsv(const StillEarth &earth, const Slowing &slowing, double latitudeDeg, double longitudeDeg)
{
    std::string out = "years,day_hours,here_above_the_sea_m,here_under_the_sea,air_pressure_here_pa\n";
    constexpr int kLines = 100;
    for (int line = 0; line <= kLines; ++line)
    {
        const double years = slowing.years * line / kLines, turning = slowing.at(years * kYearS);
        const StillEarth::Spot s = earth.at(latitudeDeg, longitudeDeg, turning, true);
        for (const double v : {years, StillEarth::dayHours(turning), s.aboveSeaM, s.water ? 1.0 : 0.0})
            out += number(v) + ",";
        out += number(s.airKPa * 1000) + "\n";
    }
    return out;
}

std::string toJson(const Volcano &volcano, const Weather &weather, const VolcanoToll *toll, double latitudeDeg, double longitudeDeg)
{
    const Eruption &eruption = volcano.eruption;
    const VolcanoScenario &s = eruption.scenario();
    JsonObject all, vent, world, killed, here;
    const auto range = [](JsonObject &to, const char *name, const Range &r) {
        JsonObject o;
        o.add("low", r.low), o.add("best", r.best), o.add("high", r.high);
        to.raw(name, o.str());
    };
    vent.add("latitude_deg", volcano.latitudeDeg), vent.add("longitude_deg", volcano.longitudeDeg);
    all.raw("volcano", vent.str());
    all.add("magma_km3", s.magmaKm3), all.add("hours", s.hours), all.add("sulphur_dioxide_million_tonnes", s.sulphurMt), all.add("month", s.month + 1), all.add("share_that_rises_as_ash", s.ashShare);
    all.add("ash_kg", eruption.ashKg()), all.add("ash_kg_per_second", eruption.kgPerSecond()), all.add("height_of_the_cloud_m", eruption.columnM());
    if (const double years = eruption.yearsBetween(); years > 0)
        all.add(s.magmaKm3 > Eruption::kCountedKm3 ? "years_between_eruptions_this_big_at_least" : "years_between_eruptions_this_big_or_bigger", years);
    range(all, "ground_under_glowing_flows_m2", eruption.flowsM2()), range(all, "longest_flow_m", eruption.flowsReachM());
    for (const auto &[name, kg] : {std::pair{"ground_with_a_metre_of_ash_m2", 1000.0}, {"ground_with_ten_centimetres_m2", 100.0}, {"ground_with_a_centimetre_m2", 10.0}, {"ground_with_a_millimetre_m2", 1.0}})
        all.add(name, volcano.ash.areaM2(kg));
    range(world, "sunlight_lost_at_worst_w_m2", eruption.darkening()), range(world, "colder_at_worst_k", eruption.coldestWorld()), world.add("coldest_after_s", eruption.coldestSeconds());
    all.raw("world", world.str());
    if (toll)
    {
        range(killed, "in_the_first_days", toll->killed);
        killed.add("in_glowing_flows", toll->inFlows), killed.add("under_roofs", toll->underRoofs), killed.add("people_with_a_centimetre_of_ash", toll->ashPeople);
        all.raw("killed_if_nobody_leaves", killed.str());
    }
    const VolcanoHere at = volcanoAt(eruption, volcano.ash, weather, volcano.latitudeDeg, volcano.longitudeDeg, latitudeDeg, longitudeDeg);
    here.add("latitude_deg", latitudeDeg), here.add("longitude_deg", longitudeDeg), here.add("distance_m", at.distanceM), here.flag("under_glowing_flows", at.flows);
    range(here, "ash_kg_m2", at.ashKgM2), here.add("ash_begins_s", at.begins), here.add("half_of_it_is_down_s", at.half), here.add("ash_ends_s", at.ends);
    range(here, "chance_of_dying", at.killed), range(here, "colder_at_worst_k", at.colder), here.add("coldest_after_s", at.coldestSeconds);
    here.add("usual_months_warm_enough_for_plants", at.usualMonths), here.add("such_months_in_the_coldest_year", at.months);
    all.raw("your_location", here.str());
    return all.str() + "\n";
}

std::string monthsCsv(const Volcano &volcano, const Weather &weather, double latitudeDeg, double longitudeDeg)
{
    std::string out = "month,world_colder_k,here_colder_low_k,here_colder_best_k,here_colder_high_k,usual_temperature_c,temperature_c\n";
    for (int month = 0; month < 12 * static_cast<int>(Eruption::kYears); ++month)
    {
        const double seconds = (month + 0.5) * kMonthS, usual = weather.celsius((volcano.eruption.scenario().month + month) % 12 + 0.5, latitudeDeg, longitudeDeg);
        const Range colder = volcano.eruption.colder(latitudeDeg, longitudeDeg, seconds);
        out += number(month) + "," + number(volcano.eruption.colderWorld(seconds).best) + "," + number(colder.low) + "," + number(colder.best) + "," + number(colder.high) + "," + number(usual) + "," + number(usual - colder.best) + "\n";
    }
    return out;
}

std::string monthsCsv(const Winter &winter, double latitudeDeg, double longitudeDeg)
{
    std::string out = "month,world_colder_k,farmland_colder_k,sea_colder_k,here_colder_k,sunlight_lost\n";
    for (int month = 0; month <= static_cast<int>(12 * Winter::kYears); ++month)
    {
        const double seconds = month * kMonthS;
        out += number(month) + "," + number(winter.colderWorld(seconds)) + "," + number(winter.colderFarms(seconds)) + "," + number(winter.colderSea(seconds)) + "," + number(winter.colder(latitudeDeg, longitudeDeg, seconds)) + "," + number(winter.darker(seconds)) + "\n";
    }
    return out;
}

std::string monthsCsv(const DarkSpread &years, double latitudeDeg, double longitudeDeg)
{
    std::string out = "month,world_colder_low_k,world_colder_best_k,world_colder_high_k,here_colder_low_k,here_colder_best_k,here_colder_high_k,sunlight_low,sunlight_best,sunlight_high,soot_best_kg,dust_and_acid_best_kg\n";
    for (int month = 0; month < static_cast<int>(12 * DarkYears::kYears); ++month)
    {
        const double days = (month + 0.5) * 365.25 / 12;
        out += number(month);
        for (const Range &r : {years.over([&](const DarkYears &y) { return y.colderWorld(days); }), years.over([&](const DarkYears &y) { return y.colder(latitudeDeg, longitudeDeg, days); }), years.over([&](const DarkYears &y) { return y.light(days); })})
            out += "," + number(r.low) + "," + number(r.best) + "," + number(r.high);
        out += "," + number(years.best->veil().sootKg(days)) + "," + number(years.best->veil().restKg(days)) + "\n";
    }
    return out;
}

std::string effectsCsv(const Nuclear &bomb, const std::vector<double> &distancesM)
{
    std::string out = "distance_m,overpressure_pa,wind_m_s,blast_arrival_s,blast_duration_s,heat_j_m2,heat_duration_s,radiation_low_gy,radiation_best_gy,radiation_high_gy\n";
    const auto cell = [&out](bool present, double value) { out += "," + (present ? number(value) : std::string()); };
    for (const double distance : distancesM)
    {
        const NuclearEffects e = bomb.effectsAt(distance);
        out += number(distance);
        cell(e.blast.has_value(), e.blast ? e.blast->overpressurePa : 0);
        cell(e.blast.has_value(), e.blast ? e.blast->windMps : 0);
        cell(e.blast.has_value(), e.blast ? e.blast->arrivalSeconds : 0);
        cell(e.blast.has_value(), e.blast ? e.blast->seconds : 0);
        cell(true, e.heat.exposureJm2);
        cell(true, e.heat.seconds);
        cell(e.dose.has_value(), e.dose ? e.dose->totalGy.low : 0);
        cell(e.dose.has_value(), e.dose ? e.dose->totalGy.best : 0);
        cell(e.dose.has_value(), e.dose ? e.dose->totalGy.high : 0);
        out += "\n";
    }
    return out;
}

std::string entryCsv(const Simulation &simulation)
{
    std::string out = "time_s,altitude_m,downrange_m,speed_m_s,width_m,energy_j,deposition_j_per_m\n";
    for (const EntryPoint &p : simulation.entry())
        out += number(p.timeSeconds) + "," + number(p.altitudeM) + "," + number(p.downrangeM) + "," + number(p.speedMps) +
               "," + number(p.widthM) + "," + number(p.energyJ) + "," + number(p.depositionJPerM) + "\n";
    return out;
}

std::string fluidJson(const Scenario &scenario, const FluidSettings &settings, const FluidProgress &p, const Air *air)
{
    JsonObject method;
    method.add("particles", static_cast<double>(p.particles));
    method.add("particle_spacing_m", p.spacingM);
    method.add("particles_across_asteroid", settings.cellsAcross);
    method.add("patch_radius_m", p.patchRadiusM);
    method.add("simulated_s", p.seconds);
    method.flag("finished", p.finished);
    method.add("energy_drift_share_of_impact", p.energyDrift);
    method.add("computing_time_s", p.workSeconds);

    const double mass = scenario.densityKgM3 * 3.14159265358979 / 6 * scenario.diameterM * scenario.diameterM * scenario.diameterM;
    JsonObject result;
    result.add("widest_cavity_diameter_m", p.widestCavityM);
    if (p.rimDiameterM > 0)
        result.add("final_rim_diameter_m", p.rimDiameterM);
    result.add("peak_pressure_pa", p.peakPressurePa);
    result.add("melted_kg", p.meltedKg);
    result.add("vaporised_kg", p.vaporisedKg);
    result.add("debris_landing_outside_patch_kg", p.fallingKg);
    result.add("debris_landing_outside_patch_asteroid_masses", p.fallingKg / mass);
    result.add("escaping_earth_kg", p.escapedKg);

    JsonObject heat;
    if (air)
    {
        const AirBudget &b = air->budget();
        heat.add("covers_s", air->until());
        heat.add("debris_energy_j", b.landedJ);
        heat.add("radiated_to_space_j", b.spaceJ);
        heat.add("radiated_to_ground_j", b.groundJ);
        heat.add("warmed_air_j", b.airJ);
        heat.add("radiated_by_air_j", b.airGlowJ);
        heat.add("carried_into_ground_j", b.buriedJ);
        heat.add("still_in_debris_j", b.debrisJ);
        heat.add("falls_later_j", b.laterJ);
    }

    JsonObject all;
    all.raw("method", method.str());
    all.raw("result", result.str());
    all.raw("falling_debris", air ? heat.str() : "null");
    return all.str();
}

std::string worldCsv(const Air &air)
{
    std::string out = "time_s,mean_air_temperature_k,hottest_air_k,strongest_wind_m_s,strongest_wind_distance_m,heat_at_ground_w_m2,heat_so_far_j_m2,rock_fallen_kg_m2\n";
    for (double t = 0; t <= air.until(); t += 300)
        if (const std::optional<World> w = air.worldAt(t))
        {
            for (const double v : {t, w->airK, w->hottestAirK, w->windMps, w->windDistanceM, w->groundFluxWm2, w->groundHeatJm2})
                out += number(v) + ",";
            out += number(w->rockKgM2) + "\n";
        }
    return out;
}

// Blank cells where the flying rock has swept the air away, or inside the rock simulation's patch.
static std::string airRow(const Air &air, double seconds, double distanceM, double bearingRad)
{
    const std::optional<AirRing> a = air.airAt(distanceM, seconds);
    const std::optional<Sky> s = air.skyAt(distanceM, bearingRad, seconds);
    std::string out = a ? number(a->overpressurePa) + "," + number(a->windMps) + "," + number(a->temperatureK) : ",,";
    out += ",";
    // The debris overhead and the hot air both send heat down.
    out += s ? number(s->temperatureK) + "," + number(s->groundFluxWm2 + (a ? a->groundFluxWm2 : 0)) + "," + number(s->rockKgM2) : ",,";
    return out + "\n";
}
constexpr const char *kAirColumns = "overpressure_pa,wind_m_s,air_temperature_k,sky_temperature_k,heat_at_ground_w_m2,rock_fallen_kg_m2\n";

std::string airCsv(const Air &air, const std::vector<double> &distancesM)
{
    std::string out = std::string("time_s,distance_m,bearing_deg,") + kAirColumns;
    for (double t = 600; t <= air.until(); t += 600)
        for (const double distance : distancesM)
            for (const double bearing : {0.0, 90.0, 180.0})
                if (air.airAt(distance, t) || air.skyAt(distance, 0, t))
                    out += number(t) + "," + number(distance) + "," + number(bearing) + "," + airRow(air, t, distance, bearing * 3.14159265358979 / 180);
    return out;
}

std::string placeCsv(const Air &air, double distanceM, double bearingRad)
{
    std::string out = std::string("time_s,") + kAirColumns;
    for (double t = 0; t <= air.until(); t += 300)
        out += number(t) + "," + airRow(air, t, distanceM, bearingRad);
    return out;
}

std::string seaCsv(const std::vector<SeaPlace> &places)
{
    std::string out = "place,latitude_deg,longitude_deg,ground_height_m,distance_to_coast_m,first_wave_s,highest_wave_s,wave_at_sea_low_m,wave_at_sea_best_m,wave_at_sea_high_m,wave_on_shore_best_m,runs_inland_m,water_over_the_place_m\n";
    for (const SeaPlace &p : places)
    {
        const bool wave = p.sea.arrivalSeconds >= 0;
        out += quoted(p.name) + "," + number(p.latitudeDeg) + "," + number(p.longitudeDeg) + "," + number(p.sea.place.heightM) + "," + number(1000 * p.sea.coastKm);
        for (const double v : {p.sea.arrivalSeconds, p.sea.peakSeconds, p.sea.peakM.low, p.sea.peakM.best, p.sea.peakM.high, p.sea.shoreM.best, 1000 * p.sea.inlandKm, p.sea.floodM})
            out += "," + (wave ? number(v) : std::string()); // blank if none has come
        out += "\n";
    }
    return out;
}

std::string piecesCsv(const Comet &comet, const Comet::Toll &toll)
{
    std::string out = "piece,after_the_first_s,latitude_deg,longitude_deg,heading_deg,angle_deg,diameter_m,speed_m_s,water_depth_m,burst_altitude_m,crater_diameter_m,energy_mt,killed_if_alone\n";
    for (std::size_t i = 0; i < comet.pieces().size(); ++i)
    {
        const CometPiece &p = comet.pieces()[i];
        const Scenario &s = comet.hit(i).scenario();
        const Summary &m = comet.hit(i).summary();
        out += std::to_string(i + 1);
        for (const double v : {p.seconds, p.latitudeDeg, p.longitudeDeg, p.headingDeg, s.angleDeg, s.diameterM, s.speedMps, s.waterDepthM, m.outcome == Outcome::Airburst ? m.burstAltitudeM : 0.0, m.craterDiameterM.best, m.entryEnergyMt})
            out += "," + number(v);
        out += "," + (i < toll.alone.size() ? number(toll.alone[i]) : std::string()) + "\n";
    }
    return out;
}
} // namespace impact
