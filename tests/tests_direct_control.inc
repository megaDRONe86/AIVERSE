// directly controlled heroes (rules "directControl", DirectControl.h; client model DirectControls.h): input packing, movement, walls,
// unit bodies, auto-fire / aim policy, abilities, bots, determinism, saves and rollback snapshots.
#include "engine/game/DirectControl.h"
#include "engine/view/game/DirectControls.h"
#include "engine/view/game/DirectControlPrediction.h"
#include "engine/platform/PlatformCommon.h"

namespace {
const char* kDirectControlRules = R"J({
  "victory": "noUnits",
  "resources": {"gold": {"start": 0}},
  "directControl": {
    "heroes": ["drone"],
    "move": {"accel": 36, "decel": 54, "turnRate": 720},
    "input": {"sectors": 45, "magnitudeSteps": 1, "deadzone": 0.05},
    "aim": {"snapCone": 15},
    "autoFire": {"whileMoving": false, "retarget": "nearest", "interval": 0.2, "switchMargin": 0.5, "lineOfFire": true}
  },
  "types": {
    "drone": {"health": {"max": 600}, "move": {"speed": 6, "radius": 0.45}, "sight": 12,
              "weapons": [{"range": 6, "damage": 10, "cooldown": 0.3}],
              "abilities": [{"id": "missile", "target": "point", "range": 8, "cooldown": 5, "autocast": false,
                             "effects": [{"type": "damage", "amount": 90, "radius": 1.5}]}]},
    "dummy": {"health": {"max": 100000}, "move": {"speed": 0, "radius": 0.4}, "sight": 2},
    "mover": {"health": {"max": 300}, "move": {"speed": 2, "radius": 0.4}, "sight": 8, "weapons": [{"range": 0.5, "damage": 1, "cooldown": 1}]}
  }
})J";

// 32x16 map; a wall column x = 12 (rows 2..13) unless `noWall`
std::string directControlMap(const std::string& entities, bool wall = true) {
    std::string rows;
    for (int y = 0; y < 16; ++y) {
        std::string r(32, '.');
        if (wall && y >= 2 && y <= 13) r[12] = '#';
        rows += std::string(y ? "," : "") + "\"" + r + "\"";
    }
    return R"({"size":[32,16],"players":[{"name":"A","team":1},{"name":"B","team":2}],"terrain":{"rows":[)" + rows + "]},\"entities\":[" + entities + "]}";
}

game::DirectControlPilot& pilot(Simulation& sim, uint8_t p) { return game::sideOf<game::DirectControlPilot>(sim.world(), p); }
Vec3 tdPos(Simulation& sim, Entity e) { return sim.world().get<Transform>(e).pos; }
void steer(Simulation& sim, uint8_t p, Vec3 dir, int mag = 1000, bool aim = false, Vec3 aimDir = {}) {
    game::direct_control::Input in;
    in.moveAngle = game::directControlAngleOf(dir); in.moveMag = mag;
    in.aim = aim; in.aimAngle = aim ? game::directControlAngleOf(aimDir) : 0;
    Command c; c.player = p; c.type = game::kCmdDirectControl; c.param = game::direct_control::pack(in);
    sim.submit(c);
}
const Vec3 kEast{Real::fromInt(1), Real{}, Real{}}, kNorth{Real{}, Real{}, Real::fromInt(-1)}, kSouth{Real{}, Real{}, Real::fromInt(1)};
} // namespace

TEST(direct_control_input_packing_and_quantization) {
    game::direct_control::Input in;
    in.moveAngle = 12345; in.moveMag = 777; in.aimAngle = 54321; in.aim = true; in.fire = true;
    CHECK(game::direct_control::unpack(game::direct_control::pack(in)) == in);
    in.moveMag = 5000;   // clamped on the wire
    CHECK(game::direct_control::unpack(game::direct_control::pack(in)).moveMag == 1000);
    // 45 sectors (Drone Fall GD_Input): 8 degree steps, nearest sector, wraps to 0
    std::set<int32_t> seen;
    for (int a = 0; a < 65536; a += 97) seen.insert(game::direct_control::quantizeAngle(a, 45));
    CHECK(seen.size() == 45);
    CHECK(game::direct_control::quantizeAngle(65535, 45) == 0 && game::direct_control::quantizeAngle(-1, 45) == 0);
    CHECK(game::direct_control::quantizeAngle(16384, 4) == 16384 && game::direct_control::quantizeAngle(16384 + 8000, 4) == 16384);
    // magnitude: dead zone, then ceil to steps (magnitudeStep 1 = full speed or nothing)
    CHECK(game::direct_control::quantizeMag(40, 1, 50) == 0 && game::direct_control::quantizeMag(60, 1, 50) == 1000);
    CHECK(game::direct_control::quantizeMag(260, 4, 50) == 500 && game::direct_control::quantizeMag(1000, 0, 0) == 1000);
    // binary-turn directions: 0 = +z, a quarter = +x
    Vec3 d = game::directControlDirection(16384);
    CHECK(d.x == Real::fromInt(1) && fxAbs(d.z) <= fromQ16(2));
    CHECK(game::directControlAngleOf(kEast) == 16384 && game::directControlAngleOf(kSouth) == 0 && game::directControlAngleOf(kNorth) == 32768);
}

TEST(direct_control_rules_parse_and_errors) {
    std::vector<std::string> ids = {"drone", "dummy"};
    auto r = game::parseDirectControl(Json::parse(R"({"heroes": "drone", "move": {"turnRate": 360}, "autoFire": {"cone": 90, "retarget": "keep"}})"), ids);
    CHECK(r.enabled && r.heroTypes.size() == 1 && r.turnRate == Real::fromInt(1) && r.retarget == game::RetargetMode::Keep);
    CHECK(fxAbs(r.autoCos - Real::fromRatio(7071, 10000)) < Real::fromRatio(1, 100));   // cos 45
    CHECK(!game::parseDirectControl(Json(), ids).enabled);
    auto throws = [&](const char* j) { try { game::parseDirectControl(Json::parse(j), ids); return false; } catch (const std::exception&) { return true; } };
    CHECK(throws(R"({"heroes": ["ghost"]})"));
    CHECK(throws(R"({"heroes": []})"));
    CHECK(throws(R"({"heroes": "drone", "autoFire": {"retarget": "random"}})"));
    CHECK(throws(R"({"heroes": "drone", "input": {"deadzone": 1.5}})"));
    CHECK(throws(R"({"heroes": "drone", "aim": {"snapCone": 200}})"));
}

TEST(direct_control_hero_accelerates_slides_and_respects_walls) {
    auto sim = makeSimJson(kDirectControlRules, directControlMap(R"({"type":"drone","owner":1,"pos":[6.5,8.5]},{"type":"dummy","owner":2,"pos":[30.5,1.5]})"));
    CHECK(game::directControlRules(sim->world()));
    Entity hero = game::directControlHeroOf(*sim, 1);
    CHECK(hero.valid() && (sim->world().get<game::Unit>(hero).flags & game::kUnitPossessed));
    CHECK(!game::directControlHeroOf(*sim, 2).valid());   // player 2 has no drone
    steer(*sim, 1, kEast);
    sim->step(); sim->step(); sim->step();   // the command executes after the input delay
    const Real v1 = pilot(*sim, 1).vel.length();
    CHECK(v1 > Real{} && v1 < Real::fromInt(6));   // accelerating (36 / s^2), not at top speed yet
    run(*sim, 1.0);
    CHECK(fxAbs(pilot(*sim, 1).vel.length() - Real::fromInt(6)) < Real::fromRatio(1, 10) || tdPos(*sim, hero).x > Real::fromInt(11));
    run(*sim, 2.0);
    // the wall at x = 12: the body (radius 0.45) stops against it
    Vec3 p = tdPos(*sim, hero);
    CHECK(p.x < Real::fromInt(12) - Real::fromRatio(4, 10) && p.x > Real::fromInt(11));
    CHECK(pilot(*sim, 1).vel.x == Real{});
    // diagonal into the wall: slides along it (z changes, x stays against the wall)
    const Real z0 = p.z;
    steer(*sim, 1, Vec3{Real::fromInt(1), Real{}, Real::fromInt(1)});
    run(*sim, 0.6);
    Vec3 q = tdPos(*sim, hero);
    CHECK(q.z > z0 + Real::fromInt(1) && q.x < Real::fromInt(12) - Real::fromRatio(4, 10));
    // release: brakes to a stop (decel), facing kept
    steer(*sim, 1, {}, 0);
    run(*sim, 0.5);
    CHECK(pilot(*sim, 1).vel.length() == Real{});
    const Vec3 rest = tdPos(*sim, hero);
    run(*sim, 0.5);
    CHECK(tdPos(*sim, hero) == rest);
    // RTS orders never reach a hero
    Command mv; mv.player = 1; mv.type = game::kCmdMove; mv.units = {hero}; mv.point = {Real::fromInt(3), Real{}, Real::fromInt(3)};
    sim->submit(mv);
    run(*sim, 1.0);
    CHECK(tdPos(*sim, hero) == rest);
    // invalid input is clamped / ignored: player 0, unknown slot, hero of nobody
    Command bad; bad.player = 7; bad.type = game::kCmdDirectControl; bad.param = -1;
    sim->submit(bad);
    sim->step();
}

TEST(direct_control_hero_bodies_push_out_of_units) {
    auto sim = makeSimJson(kDirectControlRules, directControlMap(R"({"type":"drone","owner":1,"pos":[4.5,8.5]},{"type":"dummy","owner":1,"pos":[7.5,8.5]},{"type":"dummy","owner":2,"pos":[30.5,1.5]})", false));
    Entity hero = game::directControlHeroOf(*sim, 1);
    Entity block = findType(*sim, "dummy", 1);
    steer(*sim, 1, kEast);
    Real minGap = Real::fromInt(100);
    for (int i = 0; i < 40; ++i) { sim->step(); minGap = fxMin(minGap, (tdPos(*sim, block) - tdPos(*sim, hero)).xz().length()); }
    CHECK(minGap >= Real::fromRatio(80, 100));   // radius 0.45 + 0.4: pressed against it, never through it
    CHECK(minGap <= Real::fromRatio(90, 100));   // it did reach the body
    // pressing on: the round body is slid around, as a hero brushing past a unit
    run(*sim, 2.0);
    CHECK(tdPos(*sim, hero).x > tdPos(*sim, block).x || fxAbs(tdPos(*sim, hero).z - tdPos(*sim, block).z) > Real::fromRatio(8, 10));
}

TEST(direct_control_autofire_nearest_line_of_fire_and_moving) {
    // enemy A at 3 cells behind the wall (x 12), enemy B at 5 cells in the open
    auto sim = makeSimJson(kDirectControlRules, directControlMap(R"({"type":"drone","owner":1,"pos":[10.5,8.5]},
        {"type":"dummy","owner":2,"pos":[13.5,8.5]},{"type":"dummy","owner":2,"pos":[10.5,13.5]})"));
    Entity hero = game::directControlHeroOf(*sim, 1);
    Entity behind, open;
    sim->world().each<game::Unit, Owner, Transform>([&](Entity e, game::Unit&, Owner& o, Transform& t) {
        if (o.player != 2) return;
        if (t.pos.x > Real::fromInt(13)) behind = e; else open = e;
    });
    run(*sim, 0.5);
    CHECK(pilot(*sim, 1).target == open);                                   // the nearer one is behind the wall
    CHECK(sim->world().get<game::Combat>(hero).target == open);            // the weapon system fires at it
    CHECK(sim->world().get<game::Unit>(open).hp < Real::fromInt(100000));
    // moving: auto-fire holds (whileMoving false)
    steer(*sim, 1, kNorth);
    run(*sim, 0.3);
    CHECK(!pilot(*sim, 1).target.valid());
    // standing again on the far side of the wall's end: the other one is nearer now and visible
    steer(*sim, 1, {}, 0);
    run(*sim, 1.0);
    (void)behind;
}

TEST(direct_control_retarget_nearest_with_margin_and_keep) {
    const std::string ents = R"({"type":"drone","owner":1,"pos":[4.5,8.5]},{"type":"dummy","owner":2,"pos":[8.5,8.5]},{"type":"mover","owner":2,"pos":[9.5,10.5]})";
    for (int keep = 0; keep < 2; ++keep) {
        std::string rules = kDirectControlRules;
        if (keep) rules.replace(rules.find("\"retarget\": \"nearest\""), 21, "\"retarget\": \"keep\"   ");
        auto sim = makeSimJson(rules, directControlMap(ents, false));
        Entity dummy = findType(*sim, "dummy", 2), mover = findType(*sim, "mover", 2);
        run(*sim, 0.5);
        CHECK(pilot(*sim, 1).target == dummy);
        // the mover walks up to the hero: nearest switches to it (closer by more than the margin), keep stays
        Command mv; mv.player = 2; mv.type = game::kCmdMove; mv.units = {mover}; mv.point = {Real::fromRatio(55, 10), Real{}, Real::fromRatio(85, 10)};
        sim->submit(mv);
        run(*sim, 2.5);
        CHECK(pilot(*sim, 1).target == (keep ? dummy : mover));
    }
}

TEST(direct_control_face_target_while_walking) {
    // aim.faceTarget: auto-firing while walking east at a dummy to the south, the hero keeps facing the dummy
    // (strafes) instead of turning back to the walk between the shots
    std::string rules = kDirectControlRules;
    auto set = [&rules](const std::string& from, const std::string& to) { rules.replace(rules.find(from), from.size(), to); };
    set("\"aim\": {\"snapCone\": 15}", "\"aim\": {\"snapCone\": 15, \"faceTarget\": true}");
    set("\"whileMoving\": false", "\"whileMoving\": true");
    auto sim = makeSimJson(rules, directControlMap(R"({"type":"drone","owner":1,"pos":[4.5,6.5]},{"type":"dummy","owner":2,"pos":[6.5,10.5]})", false));
    Entity dummy = findType(*sim, "dummy", 2);
    steer(*sim, 1, kEast);
    for (int i = 0; i < 6; ++i) {
        run(*sim, 0.1);
        CHECK(pilot(*sim, 1).target == dummy);
        const Vec3 f = sim->world().get<game::Unit>(game::directControlHeroOf(*sim, 1)).facing;
        const Vec3 to = tdPos(*sim, dummy) - tdPos(*sim, game::directControlHeroOf(*sim, 1));
        if (i >= 2) CHECK(f.dot(to / to.length()) > Real::fromRatio(95, 100));   // after the first turn (turnRate)
    }
    CHECK(tdPos(*sim, game::directControlHeroOf(*sim, 1)).x > Real::fromRatio(55, 10));   // it did walk east
}

TEST(direct_control_aim_snaps_inside_the_cone) {
    // near enemy 40 degrees off the aim, far enemy 5 degrees off: the aim snaps to the far one
    auto sim = makeSimJson(kDirectControlRules, directControlMap(R"({"type":"drone","owner":1,"pos":[4.5,8.5]},
        {"type":"dummy","owner":2,"pos":[6.5,10.2]},{"type":"mover","owner":2,"pos":[9.5,8.9]})", false));
    Entity far = findType(*sim, "mover", 2), near = findType(*sim, "dummy", 2);
    run(*sim, 0.3);
    CHECK(pilot(*sim, 1).target == near);   // auto-fire: the nearest
    steer(*sim, 1, {}, 0, true, kEast);
    run(*sim, 0.3);
    CHECK(pilot(*sim, 1).target == far);
    CHECK(sim->world().get<game::Unit>(game::directControlHeroOf(*sim, 1)).facing.x > Real::fromRatio(9, 10));   // faces the aim / target
    steer(*sim, 1, {}, 0, true, kNorth);   // nothing in that cone: holds fire
    run(*sim, 0.3);
    CHECK(!pilot(*sim, 1).target.valid());
    // aiming fires while moving
    steer(*sim, 1, kSouth, 1000, true, kEast);
    run(*sim, 0.2);
    CHECK(pilot(*sim, 1).target == far);
}

TEST(direct_control_ability_fires_along_the_aim) {
    auto sim = makeSimJson(kDirectControlRules, directControlMap(R"({"type":"drone","owner":1,"pos":[4.5,8.5]},{"type":"mover","owner":2,"pos":[11.5,8.5]})", false));
    Entity foe = findType(*sim, "mover", 2);
    steer(*sim, 1, {}, 0, true, kEast);
    run(*sim, 0.2);
    Command c; c.player = 1; c.type = game::kCmdDirectControlAbility; c.param = 0;   // no point: along the aim, at full range (8)
    sim->submit(c);
    run(*sim, 0.3);
    CHECK(!sim->world().alive(foe) || sim->world().get<game::Unit>(foe).hp <= Real::fromInt(300 - 90));
    const auto* st = sim->world().tryGet<game::AbilityState>(game::directControlHeroOf(*sim, 1));
    CHECK(st && st->readyAt[0] > sim->tick());   // cooling down: a second press is ignored
    c.param = 5;   // no such ability
    sim->submit(c);
    run(*sim, 0.2);
}

TEST(direct_control_respawn_bots_determinism_save_and_rollback) {
    std::string rules = kDirectControlRules;
    rules.replace(rules.find("\"heroes\": [\"drone\"],"), 20, "\"heroes\": [\"drone\"], \"respawn\": 2,");
    const std::string map = directControlMap(R"({"type":"drone","owner":1,"pos":[3.5,8.5]},{"type":"drone","owner":2,"pos":[28.5,8.5]},
        {"type":"mover","owner":2,"pos":[26.5,4.5]},{"type":"mover","owner":1,"pos":[5.5,12.5]})");
    auto play = [&](Simulation& sim, int ticks, std::vector<uint64_t>* sums) {
        game::ComputerPlayer a(1, 7), b(2, 7);
        for (int i = 0; i < ticks; ++i) {
            a.update(sim); b.update(sim);
            sim.step();
            if (sums && i % 50 == 0) sums->push_back(sim.checksum());
        }
    };
    auto s1 = makeSimJson(rules, map, 3), s2 = makeSimJson(rules, map, 3);
    std::vector<uint64_t> c1, c2;
    play(*s1, 900, &c1);
    play(*s2, 900, &c2);
    CHECK(c1 == c2);
    // the bots steered their heroes (commands of type kCmdDirectControl) and the heroes fought
    CHECK(pilot(*s1, 1).inputTick > 0 && pilot(*s1, 2).inputTick > 0);
    // a hero that dies respawns at home after 2 s
    Entity h1 = game::directControlHeroOf(*s1, 1);
    if (h1.valid()) {
        s1->world().get<game::Unit>(h1).hp = Real{};
        run(*s1, 0.2);
        CHECK(!game::directControlHeroOf(*s1, 1).valid() && pilot(*s1, 1).respawnAt > 0);
        // the respawn: checked on the tick the hero reappears (after that its bot may already walk it away; how far
        // depends on the match so far, which differs between the numeric modes)
        Entity h2;
        int waited = 0;
        for (; waited < 3 * int(s1->tickRate()) && !h2.valid(); ++waited) { s1->step(); h2 = game::directControlHeroOf(*s1, 1); }
        CHECK(waited >= int(s1->tickRate()) * 3 / 2);   // ~1.8 s after the 0.2 s above
        CHECK(h2.valid() && h2 != h1 && (tdPos(*s1, h2) - Vec3{Real::fromRatio(35, 10), Real{}, Real::fromRatio(85, 10)}).xz().length() < Real::fromInt(2));
    }
    // save state: a loaded copy plays on bit-identically
    std::string save = s1->serialize();
    auto s3 = makeSimJson(rules, map, 3);
    std::string err;
    CHECK(s3->deserialize(save, &err));
    CHECK(s3->checksum() == s1->checksum());
    steer(*s1, 1, kNorth); steer(*s3, 1, kNorth);
    run(*s1, 1.0); run(*s3, 1.0);
    CHECK(s3->checksum() == s1->checksum());
    // rollback snapshot: restore, replay the same input, same state
    SimSnapshot snap;
    s1->saveState(snap);
    steer(*s1, 1, kEast, 1000, true, kSouth);
    run(*s1, 1.0);
    const uint64_t after = s1->checksum();
    const Vec3 vel = pilot(*s1, 1).vel;
    s1->loadState(snap);
    steer(*s1, 1, kEast, 1000, true, kSouth);
    run(*s1, 1.0);
    CHECK(s1->checksum() == after && pilot(*s1, 1).vel == vel);
}

TEST(direct_control_games_without_the_block_are_untouched) {
    auto sim = makeSimJson(R"({"types": {"u": {"health": {"max": 10}, "move": {"speed": 1}}}})", directControlMap(R"({"type":"u","owner":1,"pos":[3.5,3.5]})"));
    CHECK(!game::directControlRules(sim->world()) && !game::directControlStore(*sim));
    Command c; c.player = 1; c.type = game::kCmdDirectControl; c.param = 123;
    sim->submit(c);
    run(*sim, 0.5);   // ignored silently
}

TEST(direct_control_controls_sticks_keys_quantize_and_camera) {
    std::vector<std::string> ids = {"drone"};
    game::DirectControlRules r = game::parseDirectControl(Json::parse(R"({"heroes": "drone", "input": {"sectors": 8, "magnitudeSteps": 2}})"), ids);
    game::Rules rts;
    rts.types.resize(1);
    rts.types[0].id = "drone";
    game::AbilityDef ab; ab.id = "missile";
    rts.types[0].abilities.push_back(ab);
    Json gj = Json::parse(R"({"directControl": {"touchControls": "always",
        "joystick": {"mode": "floating", "radius": 50, "deadzone": 0.1, "area": [0, 0.5, 0.5, 1]},
        "aimStick": {"enabled": true, "radius": 50, "area": [0.5, 0.5, 1, 1]},
        "buttons": [{"ability": "missile", "key": "Q", "anchor": [1, 1], "offset": [-60, -200], "radius": 30}],
        "camera": {"pitch": 60, "distance": 20, "smoothing": 0, "lookAhead": 2, "bounds": true, "margin": 5}}})");
    game::DirectControls tc;
    tc.configure(gj, r, rts);
    CHECK(tc.active() && tc.config().buttons.size() == 1 && tc.config().buttons[0].abilityIndex == 0);
    CHECK(tc.config().buttons[0].key == int(platform::Key::Q) && tc.config().buttons[0].weaponStep == 0);
    {   // weapon switch buttons: a press on one is reported like an ability press, with weaponStep set
        game::DirectControls wc;
        wc.configure(Json::parse(R"({"directControl": {"touchControls": "always", "buttons": [
            {"weapon": "prev", "anchor": [1, 0.3], "offset": [-126, -40], "radius": 30},
            {"weapon": "next", "anchor": [1, 0.3], "offset": [-50, -40], "radius": 30}]}})"), r, rts);
        CHECK(wc.config().buttons.size() == 2 && wc.config().buttons[0].weaponStep == -1 && wc.config().buttons[1].weaponStep == 1);
        CHECK(wc.pointerDown(7, 800 - 50, 480 * 0.3f - 40, 800, 480, true));
        const auto pressed = wc.takeButtonEvents();
        CHECK(pressed.size() == 1 && pressed[0].button == 1);
        CHECK(!wc.draw(800, 480, {1, 1}).empty());
    }
    const float W = 1000, H = 600;
    // no input: a stop command once, then nothing
    game::DirectControlFrameInput none;
    game::direct_control::Input q = tc.compose(none, 0);
    CHECK(q.moveMag == 0 && !q.aim && tc.changed(q));
    tc.sent(q);
    CHECK(!tc.changed(tc.compose(none, 0)));
    // a press outside the area is not the stick's
    CHECK(!tc.pointerDown(1, 100, 100, W, H, true));
    // floating stick: drag right = east with the camera north up (yaw 0)
    CHECK(tc.pointerDown(2, 200, 450, W, H, true));
    tc.pointerMove(2, 260, 450);
    q = tc.compose(none, 0);
    CHECK(q.moveMag == 1000 && q.moveAngle == 16384);
    // a little deflection: half speed (2 steps), direction snapped to 8 sectors
    tc.pointerMove(2, 215, 455);
    q = tc.compose(none, 0);
    CHECK(q.moveMag == 500 && q.moveAngle % 8192 == 0);
    // drag up on screen = away from the camera: -z at yaw 0, +x when the camera looks along -x (yaw 90 degrees)
    tc.pointerMove(2, 200, 390);
    CHECK(tc.compose(none, 0).moveAngle == 32768);
    CHECK(tc.compose(none, 3.14159265f / 2).moveAngle == 49152);
    tc.pointerUp(2, 200, 390);
    CHECK(tc.compose(none, 0).moveMag == 0);
    {   // the finger is lifted while a pause takes the events: the stick is let go and the next finger gets it
        game::DirectControls lost = tc;
        CHECK(lost.pointerDown(7, 200, 400, W, H, true));
        lost.pointerMove(7, 200, 500);
        CHECK(lost.compose(none, 0).moveMag > 0);
        CHECK(!lost.pointerDown(8, 220, 400, W, H, true));   // one finger holds the stick
        lost.pointerLost(8);                                 // another finger's end changes nothing
        CHECK(lost.compose(none, 0).moveMag > 0);
        lost.pointerLost(7);
        CHECK(lost.compose(none, 0).moveMag == 0);
        CHECK(lost.pointerDown(9, 220, 400, W, H, true));
        lost.pointerUp(9, 220, 400);
        lost.pointerLost(9);
        CHECK(lost.takeButtonEvents().empty());
    }
    {   // a floating base moves after a finger that runs away; "follow": false keeps it where the finger landed
        for (const bool follow : {true, false}) {
            Json sj = Json::parse(follow ? R"({"directControl": {"touchControls": "always", "joystick": {"radius": 50, "area": [0, 0.5, 0.5, 1]}}})"
                                         : R"({"directControl": {"touchControls": "always", "joystick": {"radius": 50, "area": [0, 0.5, 0.5, 1], "follow": false}}})");
            game::DirectControls sc;
            sc.configure(sj, r, rts);
            CHECK(sc.pointerDown(9, 200, 450, W, H, true));
            sc.pointerMove(9, 400, 450);
            sc.pointerMove(9, 300, 450);        // back, still to the right of the landing point
            CHECK(sc.compose(none, 0).moveMag == 1000 && sc.compose(none, 0).moveAngle == (follow ? 49152 : 16384));
        }
    }
    // keys: W + D diagonal, full speed
    game::DirectControlFrameInput keys; keys.up = true; keys.right = true;
    q = tc.compose(keys, 0);
    CHECK(q.moveMag == 1000 && q.moveAngle == 16384 + 8192);
    // aim stick + mouse aim
    CHECK(tc.pointerDown(3, 800, 450, W, H, true));
    tc.pointerMove(3, 800, 500);
    q = tc.compose(none, 0);
    CHECK(q.aim && q.aimAngle == 0);   // screen down = +z
    tc.pointerUp(3, 800, 500);
    game::DirectControlFrameInput mouse; mouse.mouseAim = true; mouse.mouseDirX = -3; mouse.mouseDirZ = 0;
    q = tc.compose(mouse, 0);
    CHECK(q.aim && q.aimAngle == 49152);
    // gamepad stick with its dead zone
    game::DirectControlFrameInput pad; pad.padMoveX = 0.1f;
    CHECK(tc.compose(pad, 0).moveMag == 0);
    pad.padMoveX = 0.9f;
    CHECK(tc.compose(pad, 0).moveMag == 1000);
    // ability button: tap = one press
    CHECK(tc.buttonAt(940, 400, W, H) == 0);
    CHECK(tc.pointerDown(4, 940, 400, W, H, true));
    auto evs = tc.takeButtonEvents();
    CHECK(evs.size() == 1 && evs[0].button == 0 && evs[0].phase == direct_control::Phase::Tap && tc.takeButtonEvents().empty());
    tc.pointerUp(4, 940, 400);
    CHECK(tc.takeButtonEvents().empty());   // tap buttons: nothing on release
    // touch UI off on desktop with "auto"; the draw output exists when on
    CHECK(!tc.draw(W, H, {1.0f}).empty() && !tc.draw(W, H, {0.5f})[0].verts.empty());
    // camera: follows the hero with look-ahead, stays inside the map margin
    render::Camera cam;
    tc.snapCamera(cam, {16, 0, 8}, 32, 16);
    CHECK(std::abs(cam.target.x - 16) < 0.01f && std::abs(cam.distance - 20) < 0.01f && std::abs(cam.pitch - 60 * 3.14159265f / 180) < 0.01f);
    tc.compose(keys, 0);
    for (int i = 0; i < 60; ++i) tc.updateCamera(cam, {16, 0, 8}, true, 1.0f / 30, 32, 16);
    CHECK(cam.target.x > 16.5f && cam.target.z < 8.0f);   // ahead toward north-east
    tc.updateCamera(cam, {1, 0, 1}, true, 1.0f / 30, 32, 16);
    CHECK(cam.target.x >= 5 - 0.01f && cam.target.z >= 5 - 0.01f);   // bounds
}

TEST(direct_control_module_actions_parse_and_reject_out_of_range) {
    std::vector<std::string> ids = {"bear"};
    game::DirectControlRules r = game::parseDirectControl(Json::parse(R"({"heroes": "bear"})"), ids);
    game::Rules rts;
    rts.types.resize(1);
    rts.types[0].id = "bear";
    game::DirectControls tc;
    tc.configure(Json::parse(R"({"directControl": {"moduleActions": [
        {"action": "TaigaSwat", "command": 32768, "param": 0},
        {"action": "TaigaTrack", "command": 65535, "param": 9},
        {"action": "Engine", "command": 61, "param": 1},
        {"action": "", "command": 32768},
        {"action": "Big", "command": 70000}]}})"), r, rts);
    const auto& ma = tc.config().moduleActions;
    CHECK(ma.size() == 2);
    CHECK(ma[0].action == "TaigaSwat" && ma[0].command == 32768 && ma[0].param == 0);
    CHECK(ma[1].action == "TaigaTrack" && ma[1].command == 65535 && ma[1].param == 9);
}

// Touch buttons of InputFlow actions (game.json directControl.buttons[].action): no ability, held state for
// TopDownFire, icons, and view.control_button hiding (hidden buttons take no touches; hiding a held one releases it).
TEST(direct_control_action_buttons_show_hide_and_hold) {
    std::vector<std::string> ids = {"bear"};
    game::DirectControlRules r = game::parseDirectControl(Json::parse(R"({"heroes": "bear"})"), ids);
    game::Rules rts;
    rts.types.resize(1);
    rts.types[0].id = "bear";
    game::DirectControls tc;
    tc.configure(Json::parse(R"({"directControl": {"touchControls": "always", "buttons": [
        {"action": "TopDownFire", "mode": "hold", "anchor": [1, 1], "offset": [-60, -60], "radius": 30,
         "icon": "ui/run.png", "color": [1, 0.8, 0.5]},
        {"action": "TaigaSwat", "id": "swat", "shown": false, "anchor": [1, 1], "offset": [-160, -60], "radius": 30}],
        "moduleActions": [{"action": "TaigaSwat", "command": 32771, "param": 0}]}})"), r, rts);
    const auto& bs = tc.config().buttons;
    CHECK(bs.size() == 2 && bs[0].abilityIndex == -1 && bs[0].id == "TopDownFire" && bs[0].icon == "ui/run.png");
    CHECK(bs[1].id == "swat" && !tc.shown(1) && tc.shown(0) && std::abs(bs[0].color[1] - 0.8f) < 1e-6f);
    const float W = 1000, H = 600;
    // hold: held while the finger stays
    CHECK(!tc.actionHeld("TopDownFire"));
    CHECK(tc.pointerDown(1, 940, 540, W, H, true));
    CHECK(tc.actionHeld("TopDownFire"));
    auto evs = tc.takeButtonEvents();
    CHECK(evs.size() == 1 && evs[0].phase == direct_control::Phase::Press);
    // the hidden swat button takes no touch and is not drawn
    CHECK(tc.buttonAt(840, 540, W, H) == -1);
    const auto hidden = tc.draw(W, H, {1.0f, 1.0f});
    CHECK(hidden.size() == 2 && hidden[1].image == "ui/run.png" && hidden[1].verts.size() == 6);
    tc.setShown("swat", true);
    CHECK(tc.buttonAt(840, 540, W, H) == 1);
    CHECK(tc.draw(W, H, {1.0f, 1.0f})[0].verts.size() > hidden[0].verts.size());
    CHECK(tc.pointerDown(2, 840, 540, W, H, true));
    evs = tc.takeButtonEvents();
    CHECK(evs.size() == 1 && evs[0].button == 1 && evs[0].phase == direct_control::Phase::Tap);
    tc.pointerUp(2, 840, 540);
    // hiding a held button releases it
    tc.setShown("TopDownFire", false);
    CHECK(!tc.actionHeld("TopDownFire"));
    evs = tc.takeButtonEvents();
    CHECK(evs.size() == 1 && evs[0].button == 0 && evs[0].phase == direct_control::Phase::Release);
    // the picture of the stick goes the same way
    const size_t withStick = tc.draw(W, H, {1.0f, 1.0f})[0].verts.size();
    tc.setShown("joystick", false);
    CHECK(tc.draw(W, H, {1.0f, 1.0f})[0].verts.size() < withStick);
    tc.setShown("joystick", true);
    CHECK(tc.draw(W, H, {1.0f, 1.0f})[0].verts.size() == withStick);
    tc.pointerUp(1, 940, 540);
    CHECK(tc.takeButtonEvents().empty());
}

TEST(direct_control_arena_template_bots_finish) {
    auto sim = makeSim(std::string(AIVERSE_TEMPLATES_DIR) + "/topdown_arena", "maps/arena.json", 1);
    game::ComputerPlayer a(1, 1), b(2, 1);
    for (int i = 0; i < 20 * 900 && sim->result() == 0; ++i) { a.update(*sim); b.update(*sim); sim->step(); }
    CHECK(sim->result() != 0);
}

// ---------------------------------------------------------------- stage 2 (agent-df-hero-net): squads, free fire,
// button phases and windups, escape, extended state, client prediction
namespace {
std::string tdRules(const std::string& extra, const std::string& aim = R"("aim": {"snapCone": 15},)") {
    std::string r = kDirectControlRules;
    r.replace(r.find(R"("aim": {"snapCone": 15},)"), std::string(R"("aim": {"snapCone": 15},)").size(), aim + extra);
    return r;
}
Command abilityCmd(uint8_t p, int idx, direct_control::Phase ph, bool dir = false, Vec3 d = {}, int distance = 0) {
    direct_control::Ability a; a.index = idx; a.phase = ph;
    if (dir) { a.hasAngle = true; a.angle = game::directControlAngleOf(d); a.distance = distance; }
    Command c; c.player = p; c.type = game::kCmdDirectControlAbility; c.param = direct_control::abilityParam(a);
    return c;
}
} // namespace

TEST(direct_control_free_fire_along_the_aim_stops_on_walls) {
    const std::string rules = tdRules("", R"("aim": {"snapCone": 0, "freeFire": true},)");
    // a wall at x = 12 between the hero (9.5) and the mover (13.5): the shots fire, the wall eats them
    auto sim = makeSimJson(rules, directControlMap(R"({"type":"drone","owner":1,"pos":[9.5,8.5]},{"type":"mover","owner":2,"pos":[13.5,8.6]})"));
    Entity foe = findType(*sim, "mover", 2), hero = game::directControlHeroOf(*sim, 1);
    sim->world().get<game::Mobile>(foe).vel = {};
    steer(*sim, 1, {}, 0, true, kEast);
    run(*sim, 1.0);
    CHECK(sim->world().get<game::Unit>(foe).hp == Real::fromInt(300));
    CHECK(!pilot(*sim, 1).target.valid());
    // no wall: the first hostile body on the line takes the shots although it is not a target (no snap cone)
    auto open = makeSimJson(rules, directControlMap(R"({"type":"drone","owner":1,"pos":[9.5,8.5]},{"type":"mover","owner":2,"pos":[13.5,8.6]})", false));
    foe = findType(*open, "mover", 2);
    steer(*open, 1, {}, 0, true, kEast);
    run(*open, 1.0);
    CHECK(open->world().get<game::Unit>(foe).hp < Real::fromInt(300));
    // without freeFire the same aim fires nothing
    auto plain = makeSimJson(tdRules("", R"("aim": {"snapCone": 0},)"), directControlMap(R"({"type":"drone","owner":1,"pos":[9.5,8.5]},{"type":"mover","owner":2,"pos":[13.5,9.1]})", false));
    foe = findType(*plain, "mover", 2);
    steer(*plain, 1, {}, 0, true, kEast);
    run(*plain, 0.2);   // auto-fire may shoot until the aim arrives (input delay); from then on the aim decides
    const Real hpAimed = plain->world().get<game::Unit>(foe).hp;
    run(*plain, 1.0);
    CHECK(plain->world().get<game::Unit>(foe).hp == hpAimed);
    (void)hero;
}

TEST(direct_control_ability_buttons_release_along_the_stick_hold_and_windup) {
    std::string rules = tdRules(R"("abilities": {"hold": ["beam"]},)");
    rules.replace(rules.find(R"("effects": [{"type": "damage", "amount": 90, "radius": 1.5}]})"),
                  std::string(R"("effects": [{"type": "damage", "amount": 90, "radius": 1.5}]})").size(),
                  R"("effects": [{"type": "damage", "amount": 90, "radius": 1.5}]},
                    {"id": "beam", "target": "point", "range": 6, "cooldown": 0.5, "autocast": false, "effects": [{"type": "damage", "amount": 5, "radius": 1}]},
                    {"id": "nova", "target": "none", "range": 0, "cooldown": 3, "castTime": 0.5, "autocast": false, "effects": [{"type": "damage", "amount": 50, "radius": 3}]})");
    const std::string map = directControlMap(R"({"type":"drone","owner":1,"pos":[4.5,8.5]},{"type":"mover","owner":2,"pos":[4.5,12.5]},{"type":"mover","owner":2,"pos":[6.5,8.5]})", false);
    auto sim = makeSimJson(rules, map);
    CHECK(game::directControlRules(sim->world())->extended);
    Entity south = findType(*sim, "mover", 2);
    Entity hero = game::directControlHeroOf(*sim, 1);
    // aim button: press does nothing, release casts along the button's stick (south, full range 8 -> clamped at 4 away)
    sim->submit(abilityCmd(1, 0, direct_control::Phase::Press, true, kSouth));
    run(*sim, 0.2);
    auto* st = sim->world().tryGet<game::AbilityState>(hero);
    CHECK(!st || st->readyAt[0] <= sim->tick());
    sim->submit(abilityCmd(1, 0, direct_control::Phase::Release, true, kSouth, 500));   // half the range: 4 units south
    run(*sim, 0.3);
    st = sim->world().tryGet<game::AbilityState>(hero);
    CHECK(st && st->readyAt[0] > sim->tick());
    CHECK(sim->world().get<game::Unit>(south).hp <= Real::fromInt(300 - 90));
    // hold: press starts the beam
    sim->submit(abilityCmd(1, 1, direct_control::Phase::Press, true, kEast));
    run(*sim, 0.25);
    // ... and it repeats every cooldown while held
    st = sim->world().tryGet<game::AbilityState>(hero);
    const uint32_t first = st ? st->readyAt[1] : 0;
    CHECK(pilot(*sim, 1).held == 1 && first > 0);
    run(*sim, 1.2);
    CHECK(sim->world().get<game::AbilityState>(hero).readyAt[1] > first);   // cast again
    sim->submit(abilityCmd(1, 1, direct_control::Phase::Release));
    run(*sim, 0.25);
    CHECK(pilot(*sim, 1).held == -1);
    const uint32_t last = sim->world().get<game::AbilityState>(hero).readyAt[1];
    run(*sim, 1.0);
    CHECK(sim->world().get<game::AbilityState>(hero).readyAt[1] == last);   // stopped
    // windup: nova goes off castTime later, not at once
    sim->submit(abilityCmd(1, 2, direct_control::Phase::Tap));
    run(*sim, 0.15);
    CHECK(pilot(*sim, 1).casting == 2);
    Entity east = kNullEntity;
    sim->world().each<game::Unit, Owner>([&](Entity e, game::Unit& u, Owner& o) { if (o.player == 2 && e != south && u.hp > Real{}) east = e; });
    const Real before = east.valid() ? sim->world().get<game::Unit>(east).hp : Real{};
    run(*sim, 0.6);
    CHECK(pilot(*sim, 1).casting == -1);
    CHECK(!east.valid() || !sim->world().alive(east) || sim->world().get<game::Unit>(east).hp < before);
}

TEST(direct_control_squad_follows_the_hero_in_a_ring) {
    const std::string rules = tdRules(R"("squad": {"types": ["mover"], "radius": 2, "size": 3},)");
    auto sim = makeSimJson(rules, directControlMap(R"({"type":"drone","owner":1,"pos":[4.5,8.5]},{"type":"mover","owner":1,"pos":[3.5,6.5]},
        {"type":"mover","owner":1,"pos":[3.5,10.5]},{"type":"mover","owner":1,"pos":[2.5,8.5]},{"type":"mover","owner":1,"pos":[1.5,1.5]},
        {"type":"dummy","owner":2,"pos":[30.5,1.5]})", false));
    run(*sim, 0.25);
    auto squad = game::directControlSquadOf(*sim, 1);
    CHECK(squad.size() == 3);   // size 3: the fourth mover is no follower
    for (Entity e : squad) CHECK(game::directControlIsFollower(*sim, e) && (sim->world().get<game::Unit>(e).flags & game::kUnitFollower));
    // the hero walks east; the squad keeps up in its ring (movers are slower: give them time once the hero stops)
    steer(*sim, 1, kEast, 1000);
    run(*sim, 1.0);
    steer(*sim, 1, {}, 0);
    run(*sim, 4.0);
    const Vec3 hp = tdPos(*sim, game::directControlHeroOf(*sim, 1));
    CHECK(hp.x > Real::fromInt(8));
    for (Entity e : squad) {
        const Real d = (tdPos(*sim, e) - hp).xz().length();
        CHECK(d > Real::fromInt(1) && d < Real::fromInt(3));
    }
    // RTS orders and the computer player leave followers alone
    Command mv; mv.player = 1; mv.type = game::kCmdMove; mv.units = {squad[0]}; mv.point = {Real::fromInt(20), Real{}, Real::fromInt(2)};
    sim->submit(mv);
    run(*sim, 2.0);
    CHECK((tdPos(*sim, squad[0]) - hp).xz().length() < Real::fromInt(3));
    // determinism + saves with the extended state
    std::string save = sim->serialize();
    auto copy = makeSimJson(rules, directControlMap(R"({"type":"drone","owner":1,"pos":[4.5,8.5]},{"type":"mover","owner":1,"pos":[3.5,6.5]},
        {"type":"mover","owner":1,"pos":[3.5,10.5]},{"type":"mover","owner":1,"pos":[2.5,8.5]},{"type":"mover","owner":1,"pos":[1.5,1.5]},
        {"type":"dummy","owner":2,"pos":[30.5,1.5]})", false));
    std::string err;
    CHECK(copy->deserialize(save, &err) && copy->checksum() == sim->checksum());
    steer(*sim, 1, kSouth); steer(*copy, 1, kSouth);
    run(*sim, 1.0); run(*copy, 1.0);
    CHECK(copy->checksum() == sim->checksum() && game::directControlSquadOf(*copy, 1).size() == 3);
}

TEST(direct_control_escape_moves_the_squad_within_the_budget) {
    const std::string rules = tdRules(R"("squad": {"types": ["mover"], "radius": 1.5}, "escape": {"duration": 1, "cooldown": 3},)");
    auto sim = makeSimJson(rules, directControlMap(R"({"type":"drone","owner":1,"pos":[4.5,8.5]},{"type":"mover","owner":1,"pos":[3.5,8.5]},
        {"type":"dummy","owner":2,"pos":[30.5,1.5]})"));
    run(*sim, 0.25);
    CHECK(game::directControlEscapeBudget(*sim, mod(*sim), 1) == Real::fromInt(6));   // speed 6 * 1 s
    auto escapeTo = [&](Real x, Real z) {
        direct_control::Ability a; a.index = direct_control::kEscapeAbility; a.hasPoint = true;
        Command c; c.player = 1; c.type = game::kCmdDirectControlAbility; c.param = direct_control::abilityParam(a); c.point = {x, Real{}, z};
        sim->submit(c);
        run(*sim, 0.25);
    };
    std::string why;
    CHECK(!game::directControlEscapeAllowed(*sim, mod(*sim), 1, {Real::fromRatio(115, 10), Real{}, Real::fromRatio(85, 10)}, &why));   // 7 away: over budget
    escapeTo(Real::fromRatio(95, 10), Real::fromRatio(85, 10));   // 5 east
    Entity hero = game::directControlHeroOf(*sim, 1);
    CHECK((tdPos(*sim, hero) - Vec3{Real::fromRatio(95, 10), Real{}, Real::fromRatio(85, 10)}).xz().length() < Real::fromRatio(1, 2));
    for (Entity m : game::directControlSquadOf(*sim, 1)) CHECK((tdPos(*sim, m) - tdPos(*sim, hero)).xz().length() < Real::fromInt(2));
    CHECK(game::directControlEscapeReadyAt(*sim, 1) > sim->tick());
    escapeTo(Real::fromRatio(55, 10), Real::fromRatio(85, 10));   // cooling down: ignored
    CHECK(tdPos(*sim, hero).x > Real::fromInt(9));
    run(*sim, 3.0);
    // the wall (x = 12, rows 2..13): 3 cells away in a straight line, far more to walk around it -> refused
    CHECK(!game::directControlEscapeAllowed(*sim, mod(*sim), 1, {Real::fromRatio(135, 10), Real{}, Real::fromRatio(85, 10)}, &why) && why == "too far to walk");
    CHECK(game::directControlEscapeAllowed(*sim, mod(*sim), 1, {Real::fromRatio(115, 10), Real{}, Real::fromRatio(85, 10)}));
}

TEST(direct_control_plain_games_keep_their_hash_layout) {
    // no squad / escape / hold / windup / free fire: the extended pilot state is neither hashed nor saved
    auto a = makeSimJson(kDirectControlRules, directControlMap(R"({"type":"drone","owner":1,"pos":[4.5,8.5]},{"type":"dummy","owner":2,"pos":[30.5,1.5]})"));
    CHECK(!game::directControlRules(a->world())->extended);
    // a press / release pair is a tap there (release casts along the aim) and leaves no state behind
    a->submit(abilityCmd(1, 0, direct_control::Phase::Press, true, kEast));
    run(*a, 0.25);
    CHECK(pilot(*a, 1).held == -1);
    a->submit(abilityCmd(1, 0, direct_control::Phase::Release, true, kEast));
    run(*a, 0.25);
    auto* st = a->world().tryGet<game::AbilityState>(game::directControlHeroOf(*a, 1));
    CHECK(st && st->readyAt[0] > a->tick());
}

TEST(direct_control_outcome_freezes_once_decided) {
    std::string rules = kDirectControlRules;
    auto sim = makeSimJson(rules, directControlMap(R"({"type":"drone","owner":1,"pos":[4.5,8.5]},{"type":"mover","owner":2,"pos":[6.5,8.5]})", false));
    CHECK(sim->result() == 0 && mod(*sim).outcomeBlob(*sim).empty());
    Entity foe = findType(*sim, "mover", 2);
    sim->world().get<game::Unit>(foe).hp = Real::fromInt(1);
    run(*sim, 1.0);
    CHECK(sim->result() == 1);
    const auto blob = mod(*sim).outcomeBlob(*sim);
    const uint32_t at = mod(*sim).outcome(*sim)->tick;
    CHECK(blob.size() > 8 && blob[0] == 'O' && blob[2] == 1);
    run(*sim, 2.0);
    CHECK(mod(*sim).outcomeBlob(*sim) == blob && mod(*sim).outcome(*sim)->tick == at && sim->result() == 1);
}

namespace {
// a hero on open ground as the sim moves him (20 ticks a second, input 2 ticks late), drawn 60 times a second
struct DrawnFlight {
    game::DirectControlPrediction p{{true, 0.3f, 3, 30}};
    std::vector<std::pair<uint32_t, float>> sent;
    std::function<bool(float, float)> passable;
    float pos = 0, prev = 0, vel = 0, cur = 0, shown = 0, simSpeed = 1;
    uint32_t tick = 5;
    int frames = 0;
    float frame(float wish) {   // the drawn speed
        const uint32_t at = tick;
        sent.push_back({tick + 2, wish});
        if (++frames % 3 == 0) {
            for (auto& c : sent) if (c.first <= tick) cur = c.second;
            const float dv = cur - vel, r = (cur * cur >= vel * vel && cur * vel >= 0 ? 60 : 50) * 0.05f;
            vel = std::abs(dv) <= r ? cur : vel + (dv > 0 ? r : -r);
            prev = pos; pos += vel * simSpeed * 0.05f; ++tick;
            if (passable && !passable(pos + 0.4f, 0)) { pos = prev; vel = 0; }
        }
        game::DirectControlPrediction::Frame f;
        f.dt = 1.0f / 60; f.wishX = wish; f.sentTick = at; f.drawnTick = tick; f.alpha = float(frames % 3) / 3;
        f.delayTicks = 2; f.accel = 60; f.decel = 50; f.haveHero = true; f.radius = 0.4f;
        f.heroX = prev + (pos - prev) * f.alpha;
        p.frame(f, passable);
        float dx, dz;
        p.offset(1, true, dx, dz);
        const float last = shown;
        shown = f.heroX + dx;
        return (shown - last) * 60;
    }
};
} // namespace

TEST(direct_control_prediction_flies_evenly_from_the_first_frame) {
    for (int wait = 6; wait < 9; ++wait) {   // the stick may come at any moment of a tick
        DrawnFlight h;
        for (int i = 0; i < wait; ++i) CHECK(h.frame(0) == 0);
        CHECK(h.frame(6) > 1);               // at once
        float last = 0;
        for (int i = 0; i < 60; ++i) {       // no stop, no leap when the sim sets off behind him
            const float v = h.frame(6);
            CHECK(v > last - 0.1f && v < 6.3f && (i < 10 || v > 5.6f));
            last = v;
        }
        for (int i = 0; i < 60; ++i) { const float v = h.frame(0); CHECK(v > -0.8f && v < last + 0.3f); last = std::max(v, 0.0f); }
        CHECK(std::abs(h.shown - h.pos) < 0.05f);
    }
    DrawnFlight slow;                        // something slows the hero: he is seen slow, not torn away from the sim
    slow.simSpeed = 0.5f;
    float v = 0;
    for (int i = 0; i < 240; ++i) v = slow.frame(6);
    CHECK(std::abs(v - 3) < 0.2f && std::abs(slow.shown - slow.pos) < 1.2f);
}

TEST(direct_control_prediction_stops_at_walls_and_blends_corrections) {
    DrawnFlight h;
    h.passable = [](float x, float) { return x < 3; };
    for (int i = 0; i < 120; ++i) { const float v = h.frame(6); CHECK(v > -0.4f && h.shown <= 2.61f); }
    CHECK(h.shown > 2.4f);
    auto& p = h.p;
    float dx, dz;
    p.offset(2, false, dx, dz);
    CHECK(dx == 0 && dz == 0);   // other objects: no prediction
    // rollback corrections blend in (and snap when large)
    p.beforeRollback({{7, {1.0f, 0.0f}}, {8, {0.0f, 0.0f}}});
    p.afterRollback({{7, {0.5f, 0.0f}}, {8, {9.0f, 0.0f}}});
    p.offset(7, false, dx, dz);
    CHECK(std::abs(dx - 0.5f) < 1e-4f);
    p.offset(8, false, dx, dz);
    CHECK(dx == 0);
    game::DirectControlPrediction::Frame none;
    none.dt = 1.0f / 60;
    for (int i = 0; i < 30; ++i) p.frame(none, {});
    p.offset(7, false, dx, dz);
    CHECK(std::abs(dx) < 0.01f);
}

TEST(frame_times_follow_the_beat_of_the_display) {
    platform::detail::FrameSmoother s;
    double real = 0, given = 0, last = 0;
    for (int i = 1; i < 600; ++i) {   // 60 Hz, the clock rounded to a millisecond, every 50th frame missed
        const double now = std::round((i + i / 50) * 1000.0 / 60) / 1000, out = s.tick(now - real);
        real = now; given += out;
        if (i > 60 && i % 50) CHECK(std::abs(out - 1.0 / 60) < 2e-4);
        if (i > 60 && i % 50 == 0) CHECK(std::abs(out - 2.0 / 60) < 3e-4);
        CHECK(std::abs(given - real) < 4e-3);
        last = out;
    }
    CHECK(last > 0);
    for (int i = 0; i < 200; ++i) { real += 1.0 / 144; last = s.tick(1.0 / 144); given += last; }   // another display
    CHECK(std::abs(last - 1.0 / 144) < 1e-4 && std::abs(given - real) < 4e-3);
}

TEST(direct_control_controls_aim_buttons_and_escape_preview) {
    std::vector<std::string> ids = {"drone"};
    game::DirectControlRules r = game::parseDirectControl(Json::parse(R"({"heroes": "drone", "escape": {"duration": 5}})"), ids);
    game::Rules rts;
    rts.types.resize(1);
    rts.types[0].id = "drone";
    game::AbilityDef ab; ab.id = "missile";
    rts.types[0].abilities.push_back(ab);
    Json gj = Json::parse(R"({"directControl": {"touchControls": "always",
        "buttons": [{"ability": "missile", "mode": "aim", "key": "Q", "anchor": [1, 1], "offset": [-60, -200], "radius": 30, "dragRadius": 100},
                    {"ability": "escape", "anchor": [1, 1], "offset": [-60, -60], "radius": 30}]}})");
    game::DirectControls tc;
    tc.configure(gj, r, rts);
    CHECK(tc.config().buttons[1].abilityIndex == direct_control::kEscapeAbility && tc.config().buttons[0].mode == game::DirectControlButtonConfig::Mode::Aim);
    const float W = 1000, H = 600;
    CHECK(tc.pointerDown(5, 940, 400, W, H, true));
    tc.pointerMove(5, 990, 400);                 // drag right by half the drag radius
    tc.pointerUp(5, 990, 400);
    auto ev = tc.takeButtonEvents();
    CHECK(ev.size() == 2 && ev[0].phase == direct_control::Phase::Press && ev[1].phase == direct_control::Phase::Release && ev[1].hasDir);
    const direct_control::Ability a = game::DirectControls::abilityEvent(ev[1], 0, 0);
    CHECK(a.hasAngle && a.angle == 16384 && a.distance == 500 && a.phase == direct_control::Phase::Release);
    tc.pointerDown(6, 940, 400, W, H, true);    // a pressed aim button cancelled by losing focus
    tc.cancelAll();
    ev = tc.takeButtonEvents();
    CHECK(ev.size() == 2 && ev[1].phase == direct_control::Phase::Cancel);
    // escape preview: walks at the hero speed, keeps walls, ends after the duration
    auto& esc = tc.escape();
    esc.begin(5, 5, 6, 1);
    auto passable = [](float x, float) { return x < 8; };
    bool done = false;
    for (int i = 0; i < 70 && !done; ++i) done = esc.update(1.0f / 60, 1, 0, passable);
    CHECK(done && !esc.active && esc.x < 8 && esc.x > 7.5f && esc.travelled <= esc.budget + 1e-3f);
}

TEST(direct_control_aim_candidates_follow_the_manual_aim_rules) {
    // hostiles in weapon range count, an own unit and a hostile out of range (but in sight) do not; sorted by handle, read-only
    auto sim = makeSimJson(kDirectControlRules, directControlMap(R"({"type":"drone","owner":1,"pos":[4.5,8.5]},
        {"type":"dummy","owner":2,"pos":[6.5,10.2]},{"type":"mover","owner":2,"pos":[9.5,8.9]},
        {"type":"dummy","owner":1,"pos":[5.5,7.5]},{"type":"dummy","owner":2,"pos":[14.5,8.5]})", false));
    run(*sim, 0.1);
    const uint64_t before = sim->checksum();
    auto c = game::directControlAimCandidates(*sim, mod(*sim), 1);
    CHECK(c.size() == 2);
    CHECK(c.size() == 2 && c[0].e.index < c[1].e.index);
    CHECK(sim->checksum() == before);
    CHECK(game::directControlAimCandidates(*sim, mod(*sim), 1, Real::fromInt(30)).size() == 3);   // a wider range override
    CHECK(game::directControlAimCandidates(*sim, mod(*sim), 1, Real::fromInt(3)).size() == 1);
}

TEST(direct_control_aim_assist_bends_touch_aim_and_taps_fire) {
    std::vector<std::string> ids = {"drone"};
    game::DirectControlRules r = game::parseDirectControl(Json::parse(R"({"heroes": "drone"})"), ids);
    game::Rules rts;
    rts.types.resize(1);
    rts.types[0].id = "drone";
    Json gj = Json::parse(R"({"directControl": {"touchControls": "always",
        "joystick": {"mode": "floating", "radius": 50, "area": [0, 0.5, 0.5, 1]},
        "aimStick": {"enabled": true, "radius": 50, "deadzone": 0.2, "area": [0.5, 0.5, 1, 1]},
        "aimAssist": {"cone": 30, "tapTime": 0.25, "tapFireTime": 0.4}}})");
    game::DirectControls tc;
    tc.configure(gj, r, rts);
    CHECK(tc.config().assist.touch && !tc.config().assist.mouse && !tc.config().assist.pad);
    const float W = 1000, H = 600;
    game::DirectControlFrameInput in;
    in.targets.push_back({11, 4, 1.5f});    // east, ~20 degrees south
    in.targets.push_back({12, 0, -6});      // north
    auto deg = [](int32_t a) { return float(a) / 65536.0f * 360.0f; };
    // touch aim east: bent to the east target, locked
    in.time = 1;
    CHECK(tc.pointerDown(1, 800, 450, W, H, true));
    tc.pointerMove(1, 850, 450);
    game::direct_control::Input q = tc.compose(in, 0);
    CHECK(q.aim && std::abs(deg(q.aimAngle) - deg(game::directControlAngleOf({Real::fromInt(4), Real{}, Real::fromRatio(3, 2)}))) < 0.5f);
    CHECK(tc.assistTarget() == 11);
    // aim 35 degrees off the locked target: kept (stickiness 1.4 * 30); a fresh target would not be taken
    tc.pointerMove(1, 828, 491);
    q = tc.compose(in, 0);
    CHECK(tc.assistTarget() == 11);
    // aim straight down (south): nothing within the cone, the raw aim stays
    tc.pointerMove(1, 800, 500);
    q = tc.compose(in, 0);
    CHECK(tc.assistTarget() == 0 && q.aimAngle == 0);
    tc.pointerUp(1, 800, 500);
    // the mouse is not assisted (assist.mouse off)
    game::DirectControlFrameInput mouse = in; mouse.mouseAim = true; mouse.mouseDirX = 3; mouse.mouseDirZ = 0;
    q = tc.compose(mouse, 0);
    CHECK(q.aim && q.aimAngle == 16384 && tc.assistTarget() == 0);
    // a tap: fire at the nearest target (east, 4.3 away) for tapFireTime, then stop
    in.time = 2;
    tc.compose(in, 0);
    CHECK(tc.pointerDown(2, 800, 450, W, H, true));
    in.time = 2.1f;
    tc.compose(in, 0);
    tc.pointerUp(2, 801, 451);
    q = tc.compose(in, 0);
    CHECK(q.aim && q.fire && tc.assistTarget() == 11);
    in.time = 2.45f;
    CHECK(tc.compose(in, 0).fire);
    in.time = 2.6f;
    q = tc.compose(in, 0);
    CHECK(!q.fire && !q.aim);
    // a long press is not a tap
    CHECK(tc.pointerDown(3, 800, 450, W, H, true));
    in.time = 3.0f;
    tc.compose(in, 0);
    tc.pointerUp(3, 800, 450);
    CHECK(!tc.compose(in, 0).fire);
    // without the block: no assist
    game::DirectControls plain;
    plain.configure(Json::parse(R"({"directControl": {"aimStick": true}})"), r, rts);
    CHECK(!plain.config().assist.any());
}

TEST(direct_control_stick_double_tap) {
    std::vector<std::string> ids = {"drone"};
    game::DirectControlRules r = game::parseDirectControl(Json::parse(R"({"heroes": "drone"})"), ids);
    game::Rules rts;
    rts.types.resize(1);
    rts.types[0].id = "drone";
    rts.types[0].abilities.resize(1);
    rts.types[0].abilities[0].id = "missile";
    game::DirectControls tc;
    tc.configure(Json::parse(R"({"directControl": {"touchControls": "always",
        "joystick": {"radius": 50, "area": [0, 0, 1, 1], "doubleTap": {"ability": "missile"}},
        "buttons": [{"ability": "missile", "id": "m", "anchor": [1, 1], "offset": [-10, -10], "radius": 5}]}})"), r, rts);
    game::DirectControlFrameInput in;
    float t = 1;
    auto wait = [&](float seconds) { t += seconds; in.time = t; tc.compose(in, 0); };
    auto touch = [&](float x, float y, float held, float drift = 0) {   // press, hold, lift; returns the taps the press made
        tc.pointerDown(1, x, y, 1000, 600, true);
        const size_t taps = tc.takeButtonEvents().size();
        wait(held);
        tc.pointerMove(1, x + drift, y);
        tc.pointerUp(1, x + drift, y);
        return taps;
    };
    wait(0.1f);
    CHECK(touch(300, 300, 0.08f) == 0);
    wait(0.1f);
    CHECK(tc.pointerDown(1, 310, 305, 1000, 600, true) && tc.takeButtonEvents().size() == 1);   // the second touch
    tc.pointerMove(1, 360, 305);
    CHECK(tc.compose(in, 0).moveMag > 0);                                                          // ... is the stick at once
    tc.pointerUp(1, 360, 305);
    wait(1);
    CHECK(touch(300, 300, 0.08f) == 0); wait(0.1f); CHECK(touch(300, 300, 0.08f) == 1);
    wait(0.1f); CHECK(touch(300, 300, 0.08f) == 0);         // the third tap begins a new pair
    wait(1);
    CHECK(touch(300, 300, 0.4f) == 0); wait(0.1f); CHECK(touch(300, 300, 0.08f) == 0);          // held: not a tap
    wait(1);
    CHECK(touch(300, 300, 0.08f, 40) == 0); wait(0.1f); CHECK(touch(300, 300, 0.08f) == 0);     // a push of the stick
    wait(1);
    CHECK(touch(300, 300, 0.08f) == 0); wait(0.6f); CHECK(touch(300, 300, 0.08f) == 0);         // too late
    wait(1);
    CHECK(touch(300, 300, 0.08f) == 0); wait(0.1f); CHECK(touch(500, 300, 0.08f) == 0);         // elsewhere
    wait(1);
    tc.setShown("m", false);
    CHECK(touch(300, 300, 0.08f) == 0); wait(0.1f); CHECK(touch(300, 300, 0.08f) == 0);         // nothing to press
}

TEST(direct_control_double_tap_on_stick) {   // "on": "stick", "rest": "stay", a button that is never drawn
    std::vector<std::string> ids = {"drone"};
    game::DirectControlRules r = game::parseDirectControl(Json::parse(R"({"heroes": "drone"})"), ids);
    game::Rules rts;
    rts.types.resize(1);
    rts.types[0].id = "drone";
    rts.types[0].abilities.resize(1);
    rts.types[0].abilities[0].id = "missile";
    game::DirectControls tc;
    tc.configure(Json::parse(R"({"directControl": {"touchControls": "always",
        "joystick": {"radius": 50, "area": [0, 0, 1, 1], "center": [0.5, 0.8], "follow": false, "rest": "stay",
                     "doubleTap": {"ability": "missile", "on": "stick", "ring": true}},
        "buttons": [{"ability": "missile", "id": "m", "anchor": [0, 0], "offset": [100, 100], "radius": 40, "drawn": false}]}})"), r, rts);
    game::DirectControlFrameInput in;
    float t = 1;
    auto wait = [&](float seconds) { t += seconds; in.time = t; tc.compose(in, 0); };
    auto tap = [&](float x, float y) {
        tc.pointerDown(1, x, y, 1000, 600, true);
        const size_t taps = tc.takeButtonEvents().size();
        wait(0.08f);
        tc.pointerUp(1, x, y);
        wait(0.1f);
        return taps;
    };
    auto steer = [&](float x, float y, float dx, float dy) {
        tc.pointerDown(1, x, y, 1000, 600, true);
        wait(0.3f);
        tc.pointerMove(1, x + dx, y + dy);
        wait(0.3f);
        tc.pointerUp(1, x + dx, y + dy);
        wait(1);
    };
    wait(0.1f);
    CHECK(tc.buttonAt(100, 100, 1000, 600) == -1);
    CHECK(tap(500, 480) == 0 && tap(510, 490) == 1);      // the stick rests at its centre
    wait(1);
    CHECK(tap(200, 200) == 0 && tap(200, 200) == 0);      // elsewhere: nothing ...
    wait(1);
    CHECK(tap(200, 200) == 0 && tap(200, 200) == 1);      // ... but the stick has moved there and stays
    wait(1);
    steer(300, 300, 45, 0);
    CHECK(tap(280, 300) == 0 && tap(300, 320) == 1);      // on the stick he has let go
    wait(1);
    steer(300, 300, 120, 0);
    CHECK(tap(420, 300) == 0 && tap(425, 305) == 1);      // where the thumb was lifted
    wait(1);
    steer(300, 300, 45, 0);
    CHECK(tap(300, 420) == 0 && tap(300, 420) == 0);      // beside it
    const size_t ringed = tc.draw(1000, 600, {0.5f})[0].verts.size();
    tc.setShown("m", false);
    CHECK(tc.draw(1000, 600, {0.5f})[0].verts.size() < ringed);   // no ring and no ability while the button is hidden
    wait(1);
    CHECK(tap(300, 420) == 0 && tap(300, 420) == 0);
}

TEST(direct_control_single_tap) {   // "taps": 1: one short tap, by the steering thumb or by the other one
    std::vector<std::string> ids = {"drone"};
    game::DirectControlRules r = game::parseDirectControl(Json::parse(R"({"heroes": "drone"})"), ids);
    game::Rules rts;
    rts.types.resize(1);
    rts.types[0].id = "drone";
    rts.types[0].abilities.resize(1);
    rts.types[0].abilities[0].id = "missile";
    game::DirectControls tc;
    tc.configure(Json::parse(R"({"directControl": {"touchControls": "always",
        "joystick": {"radius": 50, "area": [0, 0.2, 1, 1], "rest": "stay", "doubleTap": {"ability": "missile", "taps": 1}},
        "aimStick": {"enabled": false},
        "buttons": [{"ability": "missile", "id": "m", "anchor": [0, 0], "offset": [100, 60], "radius": 40, "drawn": false}]}})"), r, rts);
    game::DirectControlFrameInput in;
    float t = 1;
    auto wait = [&](float seconds) { t += seconds; in.time = t; tc.compose(in, 0); };
    auto touch = [&](int64_t id, float x, float y, float held, float dx) {
        tc.pointerDown(id, x, y, 1000, 600, true);
        wait(held);
        tc.pointerMove(id, x + dx, y);
        tc.pointerUp(id, x + dx, y);
        return tc.takeButtonEvents().size();
    };
    wait(0.1f);
    CHECK(touch(1, 300, 300, 0.08f, 0) == 1);
    CHECK(touch(1, 300, 300, 0.5f, 0) == 0);       // held: the stick
    CHECK(touch(1, 300, 300, 0.1f, 60) == 0);      // pushed: the stick
    tc.pointerDown(1, 300, 300, 1000, 600, true);
    tc.pointerMove(1, 340, 300);
    wait(0.5f);
    CHECK(touch(2, 800, 400, 0.08f, 0) == 1);      // the other thumb, while the first one steers
    CHECK(touch(2, 800, 400, 0.5f, 0) == 0);
    CHECK(!tc.pointerDown(2, 800, 50, 1000, 600, true));      // outside the area of the stick
    tc.setShown("m", false);
    CHECK(touch(2, 800, 400, 0.08f, 0) == 0);
    tc.pointerUp(1, 340, 300);
    CHECK(tc.takeButtonEvents().empty());
}

TEST(direct_control_stick_flick) {
    std::vector<std::string> ids = {"drone"};
    game::DirectControlRules r = game::parseDirectControl(Json::parse(R"({"heroes": "drone"})"), ids);
    game::Rules rts;
    rts.types.resize(1);
    rts.types[0].id = "drone";
    rts.types[0].abilities.resize(1);
    rts.types[0].abilities[0].id = "missile";
    Json gj = Json::parse(R"({"directControl": {"touchControls": "always",
        "joystick": {"radius": 50, "area": [0, 0, 1, 1], "flick": {"ability": "missile"}},
        "buttons": [{"ability": "missile", "anchor": [1, 1], "offset": [-10, -10], "radius": 5}]}})");
    game::DirectControls tc;
    tc.configure(gj, r, rts);
    game::DirectControlFrameInput in;
    float t = 1, px = 300, py = 300, fps = 60;
    // the finger goes to (x, y) in `seconds`; returns the taps it made
    auto drag = [&](float x, float y, float seconds) {
        const int n = std::max(1, int(seconds * fps + 0.5f));
        const float x0 = px, y0 = py;
        size_t taps = 0;
        for (int i = 1; i <= n; ++i) {
            px = x0 + (x - x0) * float(i) / float(n); py = y0 + (y - y0) * float(i) / float(n);
            tc.pointerMove(1, px, py);
            t += 1 / fps; in.time = t;
            tc.compose(in, 0);
            taps += tc.takeButtonEvents().size();
        }
        return taps;
    };
    CHECK(tc.pointerDown(1, px, py, 1000, 600, true));
    CHECK(drag(420, 300, 0.1f) == 0);   // the first push from rest, even far past the edge
    CHECK(drag(420, 300, 0.4f) == 0);   // held
    CHECK(drag(460, 300, 0.07f) == 1);  // a jab past the edge
    CHECK(drag(460, 300, 0.3f) == 0);
    CHECK(drag(425, 300, 0.07f) == 0);  // back
    CHECK(drag(460, 300, 0.07f) == 1);  // and forth
    CHECK(drag(460, 300, 0.3f) == 0);
    CHECK(drag(340, 300, 0.12f) == 0);  // a reversal
    CHECK(drag(340, 300, 0.3f) == 0);
    CHECK(drag(400, 380, 0.15f) == 0);  // a turn
    CHECK(drag(400, 380, 0.3f) == 0);
    CHECK(drag(440, 420, 0.6f) == 0);   // a slow pull of the base
    tc.pointerUp(1, px, py);
    CHECK(tc.pointerDown(1, 300, 300, 1000, 600, true));   // lifted and pushed again the same way
    px = py = 300;
    CHECK(drag(335, 335, 0.07f) == 1);
    tc.pointerUp(1, px, py);
    in.time = t += 1; tc.compose(in, 0);
    CHECK(tc.pointerDown(1, 300, 300, 1000, 600, true));   // too late: an ordinary start
    px = py = 300;
    CHECK(drag(335, 335, 0.07f) == 0);
    fps = 7;                             // a slow phone: the jab fits into one frame
    CHECK(drag(335, 335, 0.6f) == 0);
    CHECK(drag(370, 370, 0.07f) == 1);
    CHECK(drag(370, 370, 0.6f) == 0);
    CHECK(drag(300, 300, 0.2f) == 0);
}

TEST(direct_control_stick_pull) {
    std::vector<std::string> ids = {"drone"};
    game::DirectControlRules r = game::parseDirectControl(Json::parse(R"({"heroes": "drone"})"), ids);
    game::Rules rts;
    rts.types.resize(1);
    rts.types[0].id = "drone";
    rts.types[0].abilities.resize(1);
    rts.types[0].abilities[0].id = "missile";
    game::DirectControls tc;
    tc.configure(Json::parse(R"({"directControl": {"touchControls": "always",
        "joystick": {"radius": 50, "area": [0, 0, 1, 1], "flick": {"ability": "missile", "pull": 1.7}},
        "buttons": [{"ability": "missile", "anchor": [1, 1], "offset": [-10, -10], "radius": 5, "shown": false}]}})"), r, rts);
    CHECK(tc.pointerDown(1, 300, 300, 1000, 600, true));
    tc.pointerMove(1, 380, 300);
    CHECK(tc.takeButtonEvents().empty());        // past the edge, not far enough
    tc.pointerMove(1, 390, 300);
    CHECK(tc.takeButtonEvents().size() == 1);    // a strong pull, the hidden button is tapped once
    tc.pointerMove(1, 395, 300);
    CHECK(tc.takeButtonEvents().empty());        // the base has followed
    tc.pointerMove(1, 350, 300);
    tc.pointerMove(1, 430, 300);
    CHECK(tc.takeButtonEvents().size() == 1);
}

TEST(direct_control_speed_camera_zooms_out_and_looks_ahead) {
    std::vector<std::string> ids = {"drone"};
    game::DirectControlRules r = game::parseDirectControl(Json::parse(R"({"heroes": "drone"})"), ids);
    game::Rules rts;
    rts.types.resize(1);
    rts.types[0].id = "drone";
    game::DirectControls tc;
    tc.configure(Json::parse(R"({"directControl": {"camera": {"pitch": 90, "distance": 16, "minDistance": 8, "maxDistance": 30,
        "smoothing": 0, "lookAhead": 0, "lookAheadSmoothing": 0, "velocityLookAhead": 0.5, "maxLookAhead": 3,
        "speedZoom": {"from": 1, "to": 5, "distance": 28, "smoothing": 0}}}})"), r, rts);
    render::Camera cam;
    render::float3 hero{20, 0, 50};
    tc.snapCamera(cam, hero, 200, 100);
    CHECK(std::abs(cam.distance - 16) < 0.01f && std::abs(cam.target.x - 20) < 0.01f);
    const float dt = 1.0f / 60;
    for (int i = 0; i < 90; ++i) { hero.x += 10 * dt; tc.updateCamera(cam, hero, true, dt, 200, 100); }   // 10 units / s east
    CHECK(std::abs(tc.heroSpeed() - 10) < 0.2f);
    CHECK(std::abs(cam.distance - 28) < 0.05f);                 // pulled back
    CHECK(std::abs(cam.target.x - (hero.x + 3)) < 0.05f);       // 5 ahead, capped at 3
    CHECK(std::abs(cam.target.z - 50) < 0.05f);
    for (int i = 0; i < 90; ++i) tc.updateCamera(cam, hero, true, dt, 200, 100);   // standing
    CHECK(std::abs(cam.distance - 16) < 0.05f && std::abs(cam.target.x - hero.x) < 0.05f);
    // the player's own zoom stays under the speed part
    cam.distance = 20;
    tc.updateCamera(cam, hero, true, dt, 200, 100);
    CHECK(std::abs(cam.distance - 20) < 0.05f);
    for (int i = 0; i < 90; ++i) { hero.z += 10 * dt; tc.updateCamera(cam, hero, true, dt, 200, 100); }
    CHECK(std::abs(cam.distance - 32) < 0.05f && cam.maxDistance > 41.9f);
    // a jump (respawn) is not speed
    hero.x += 60;
    tc.updateCamera(cam, hero, true, dt, 200, 100);
    for (int i = 0; i < 90; ++i) tc.updateCamera(cam, hero, true, dt, 200, 100);
    CHECK(std::abs(cam.distance - 20) < 0.05f);
    // without the keys: the old camera
    game::DirectControls plain;
    plain.configure(Json::parse(R"({"directControl": {"camera": {"distance": 16, "smoothing": 0, "lookAhead": 0}}})"), r, rts);
    render::float3 h2{20, 0, 50};
    plain.snapCamera(cam, h2, 200, 100);
    for (int i = 0; i < 30; ++i) { h2.x += 10 * dt; plain.updateCamera(cam, h2, true, dt, 200, 100); }
    CHECK(std::abs(cam.distance - 16) < 0.01f && std::abs(cam.target.x - h2.x) < 0.01f);
}

// ---------------------------------------------------------------- squad followers fire on the move
TEST(direct_control_squad_followers_keep_walking_while_they_fire) {
    // a gunner as fast as the hero, its weapon in range of a row of targets along the hero's path: it shoots them
    // and still keeps its slot (an auto-targeting unit in range used to stop moving, the follower fell behind)
    std::string rules = tdRules(R"("squad": {"types": ["gunner"], "radius": 1.5, "fireWhileMoving": true},)");
    rules.replace(rules.find(R"("dummy":)"), 0, R"("gunner": {"health": {"max": 300}, "move": {"speed": 6, "radius": 0.4}, "sight": 8, "weapons": [{"range": 6, "damage": 5, "cooldown": 0.25}]},
    )");
    auto sim = makeSimJson(rules, directControlMap(R"({"type":"drone","owner":1,"pos":[3.5,8.5]},{"type":"gunner","owner":1,"pos":[2.5,8.5]},
        {"type":"dummy","owner":2,"pos":[8.5,13.5]},{"type":"dummy","owner":2,"pos":[14.5,13.5]},{"type":"dummy","owner":2,"pos":[20.5,13.5]})", false));
    run(*sim, 0.5);
    auto squad = game::directControlSquadOf(*sim, 1);
    CHECK(squad.size() == 1);
    Real worst{};
    steer(*sim, 1, kEast, 1000);
    for (int i = 0; i < 12; ++i) {   // 3 s east: the hero walks ~17 cells
        run(*sim, 0.25);
        const Real d = (tdPos(*sim, squad[0]) - tdPos(*sim, game::directControlHeroOf(*sim, 1))).xz().length();
        if (i >= 4 && d > worst) worst = d;
    }
    CHECK(tdPos(*sim, game::directControlHeroOf(*sim, 1)).x > Real::fromInt(16));
    CHECK(worst < Real::fromInt(4));   // kept up with the hero (slot radius 1.5)
    int hurt = 0;
    sim->world().each<game::Unit, Owner>([&](Entity, game::Unit& u, Owner& o) {
        if (o.player == 2 && u.hp < Real::fromInt(100000)) ++hurt;
    });
    CHECK(hurt >= 2);   // and shot on the way
}

// A state saved before the match end and loaded into a simulation that already reached it: the frozen outcome comes
// from the save (none here), so the computer players keep playing and the match ends identically (headless
// --verify-restore-at windows across the end desynced on the serialized pass).
TEST(direct_control_load_before_the_end_restores_no_outcome) {
    const std::string map = directControlMap(R"({"type":"drone","owner":1,"pos":[4.5,8.5]},{"type":"mover","owner":2,"pos":[6.5,8.5]})", false);
    auto sim = makeSimJson(kDirectControlRules, map);
    sim->world().get<game::Unit>(findType(*sim, "mover", 2)).hp = Real::fromInt(1);
    CHECK(sim->result() == 0);
    const std::string save = sim->serialize();
    std::vector<uint64_t> sums;
    for (int i = 0; i < 40; ++i) { sim->step(); sums.push_back(sim->checksum()); }
    CHECK(sim->result() == 1 && mod(*sim).outcome(*sim));
    std::string err;
    CHECK(sim->deserialize(save, &err));
    CHECK(sim->result() == 0 && !mod(*sim).outcome(*sim));
    for (int i = 0; i < 40; ++i) { sim->step(); CHECK(sim->checksum() == sums[size_t(i)]); }
    CHECK(sim->result() == 1);
    // saved after the end: the outcome travels with the state
    const std::string late = sim->serialize();
    auto copy = makeSimJson(kDirectControlRules, map);
    CHECK(copy->deserialize(late, &err) && copy->result() == 1 && mod(*copy).outcomeBlob(*copy) == mod(*sim).outcomeBlob(*sim));
}

// Computer pilot tuning (rules directControl.bot): orb range from the weapon, earlier crowd kiting, heal pickups when hurt,
// and goals behind walls skipped ("pathCheck").
TEST(direct_control_bot_tuning_pickups_kiting_and_reachability) {
    // 32x16, a closed box (x 18..22, y 6..10) with a pickup inside; another pickup in the open, farther away
    std::string rows;
    for (int y = 0; y < 16; ++y) {
        std::string r(32, '.');
        if (y >= 6 && y <= 10) { r[18] = r[22] = '#'; if (y == 6 || y == 10) for (int x = 18; x <= 22; ++x) r[size_t(x)] = '#'; }
        rows += std::string(y ? "," : "") + "\"" + r + "\"";
    }
    auto boxMap = [&](const std::string& entities) {
        return R"({"size":[32,16],"players":[{"name":"A","team":1},{"name":"B","team":2}],"terrain":{"rows":[)" + rows + "]},\"entities\":[" + entities + "]}";
    };
    const std::string medkit = R"("medkit": {"health": {"max": 1}, "move": {"speed": 0, "radius": 0.3}, "sight": 1},
    )";
    auto rulesWith = [&](const std::string& bot) {
        std::string r = tdRules(bot);
        r.replace(r.find(R"("dummy":)"), 0, medkit);
        return r;
    };
    const std::string ents = R"({"type":"drone","owner":1,"pos":[14.5,8.5]},{"type":"medkit","owner":0,"pos":[20.5,8.5]},{"type":"medkit","owner":0,"pos":[4.5,8.5]},{"type":"dummy","owner":2,"pos":[30.5,1.5]})";
    const std::string bot = R"("bot": {"orbRange": "weapon", "kite": {"swarmHealth": 0.9, "swarmCount": 2}, "pickups": [{"type": "medkit", "hurtBelow": 0.7, "range": 30}], "pathCheck": true},)";
    auto sim = makeSimJson(rulesWith(bot), boxMap(ents));
    const auto* td = game::directControlRules(sim->world());
    const auto& B = td->bot;
    CHECK(B.orbWeapon && B.swarmHealthMilli == 900 && B.swarmCount == 2 && B.pickups.size() == 1 && B.pathCheck);
    CHECK(game::directControlBotOrbRange(*sim, mod(*sim), 1) == Real::fromInt(6));   // the drone's weapon range
    Vec3 g; Real s;
    CHECK(!game::directControlBotPickupGoal(*sim, mod(*sim), 1, g, s));   // full health: no pickup run
    const Entity hero = game::directControlHeroOf(*sim, 1);
    sim->world().get<game::Unit>(hero).hp = Real::fromInt(300);
    CHECK(game::directControlBotPickupGoal(*sim, mod(*sim), 1, g, s) && g.x == Real::fromRatio(45, 10));   // the boxed one is nearer but unreachable
    CHECK(!game::directControlReachable(*sim, mod(*sim), hero, {Real::fromRatio(205, 10), Real{}, Real::fromRatio(85, 10)}));
    // without pathCheck the nearest one wins (the old behaviour)
    auto plain = makeSimJson(rulesWith(R"("bot": {"pickups": [{"type": "medkit", "hurtBelow": 0.7, "range": 30}]},)"), boxMap(ents));
    plain->world().get<game::Unit>(game::directControlHeroOf(*plain, 1)).hp = Real::fromInt(300);
    CHECK(game::directControlBotPickupGoal(*plain, mod(*plain), 1, g, s) && g.x == Real::fromRatio(205, 10));
    CHECK(game::directControlBotOrbRange(*plain, mod(*plain), 1) == Real::fromInt(14));
    // kiting: two armed foes close by at 80% health are a crowd with swarmHealth 0.9 / swarmCount 2, not by default
    const std::string crowd = R"({"type":"drone","owner":1,"pos":[8.5,3.5]},{"type":"mover","owner":2,"pos":[9.5,3.5]},{"type":"mover","owner":2,"pos":[8.5,4.5]})";
    auto k1 = makeSimJson(rulesWith(bot), boxMap(crowd));
    auto k0 = makeSimJson(rulesWith(""), boxMap(crowd));
    Command c;
    for (auto* k : {k1.get(), k0.get()}) { k->step(); k->world().get<game::Unit>(game::directControlHeroOf(*k, 1)).hp = Real::fromInt(480); }   // a step fills the spatial hash
    CHECK(game::directControlSteerCommand(*k1, mod(*k1), 1, tdPos(*k1, game::directControlHeroOf(*k1, 1)), Real::fromInt(1000), c));
    CHECK(!game::directControlSteerCommand(*k0, mod(*k0), 1, tdPos(*k0, game::directControlHeroOf(*k0, 1)), Real::fromInt(1000), c));
    // errors
    bool threw = false;
    try { makeSimJson(rulesWith(R"("bot": {"orbRange": "far"},)"), boxMap(ents)); } catch (const std::exception& e) { threw = std::string(e.what()).find("directControl.bot.orbRange") != std::string::npos; }
    CHECK(threw);
}

// game.json directControl.camera "fov": a narrow lens far away (20 degrees at 320 units, yaw 180) frames the hero, the clip
// planes follow the distance, the fog scales with the lens; "projection": "ortho"; the map's "camera" block overrides.
TEST(direct_control_camera_fov_far_yaw_ortho_and_map_override) {
    std::vector<std::string> ids = {"drone"};
    game::DirectControlRules r = game::parseDirectControl(Json::parse(R"({"heroes": "drone"})"), ids);
    game::Rules rts;
    rts.types.resize(1);
    rts.types[0].id = "drone";
    const Json gj = Json::parse(R"({"directControl": {"camera": {"pitch": 57.8, "yaw": 180, "distance": 320, "minDistance": 116,
        "maxDistance": 320, "smoothing": 6, "lookAhead": 0, "aimLookAhead": 0, "bounds": false, "fov": 20}}})");
    game::DirectControls tc;
    tc.configure(gj, r, rts);
    CHECK(std::abs(tc.config().camera.fov - 20) < 1e-4f && std::abs(tc.config().camera.yaw - 180) < 1e-4f);
    render::Camera cam;
    const render::float3 hero{100, 0, 60};
    tc.snapCamera(cam, hero, 200, 120);
    const float kDeg = 3.14159265f / 180;
    CHECK(std::abs(cam.fovY - 20 * kDeg) < 1e-4f && std::abs(cam.distance - 320) < 0.01f && !cam.ortho);
    CHECK(cam.zNear > 5 && cam.zNear < 10 && cam.zFar >= 4 * 320 - 1);
    auto depthOk = [](const render::Camera& c, render::float3 p, float W, float H) {   // inside the clip volume
        const render::float4 cl = (c.proj(W / H, false) * c.view()) * render::float4{p.x, p.y, p.z, 1};
        return cl.w > 0 && cl.z / cl.w > -1 && cl.z / cl.w < 1;
    };
    const float W = 720, H = 1280;   // a phone, portrait
    render::float2 sp;
    CHECK(cam.worldToScreen(hero, W, H, sp) && std::abs(sp.x - W / 2) < 1 && std::abs(sp.y - H / 2) < 1);
    CHECK(depthOk(cam, hero, W, H) && depthOk(cam, {hero.x, 20, hero.z}, W, H));
    // yaw 180: the camera stands north of the hero and looks south, so the top of the screen is +z ...
    render::float3 top, bottom;
    CHECK(cam.screenToGround(W / 2, 0, W, H, top) && cam.screenToGround(W / 2, H, W, H, bottom));
    CHECK(top.z > hero.z + 10 && bottom.z < hero.z - 10 && std::abs(top.x - hero.x) < 0.5f);
    // ... a narrow view: well under 2 * 320 * tan(10 deg) / sin(57.8 deg) of ground from top to bottom
    CHECK(top.z - bottom.z < 150 && top.z - bottom.z > 100);
    // ... and pushing the stick up walks the hero +z (toward the top of the screen)
    game::DirectControlFrameInput up; up.up = true;
    CHECK(tc.compose(up, cam.yaw).moveAngle == 0);
    // smoothing keeps yaw 180 (no spin through 0 when the angle wraps to -180)
    for (int i = 0; i < 30; ++i) tc.updateCamera(cam, {hero.x + i * 0.2f, 0, hero.z}, true, 1.0f / 60, 200, 120);
    CHECK(std::abs(std::abs(cam.yaw) - 180 * kDeg) < 1e-3f);
    // fog: as a 43-degree lens framing the same view
    CHECK(std::abs(tc.fogScale() - std::tan(10 * kDeg) / std::tan(21.5f * kDeg)) < 1e-3f);
    // orthographic: same framing, the far plane past the camera
    game::DirectControls oc;
    oc.configure(Json::parse(R"({"directControl": {"camera": {"pitch": 60, "distance": 320, "maxDistance": 320, "smoothing": 0, "lookAhead": 0,
        "fov": 20, "projection": "ortho", "bounds": false, "fogFollow": false}}})"), r, rts);
    render::Camera ocam;
    oc.snapCamera(ocam, hero, 200, 120);
    CHECK(ocam.ortho && oc.fogScale() == 1);
    CHECK(ocam.worldToScreen(hero, W, H, sp) && std::abs(sp.x - W / 2) < 1 && std::abs(sp.y - H / 2) < 1 && depthOk(ocam, hero, W, H));
    // the map's camera block: its keys over directControl.camera (pitch, distance, fov), the rest stays
    game::DirectControls mc;
    mc.configure(gj, r, rts, Json::parse(R"({"pitch": 70, "distance": 150, "fov": 30})"));
    const auto& mcc = mc.config().camera;
    CHECK(std::abs(mcc.pitch - 70) < 1e-4f && std::abs(mcc.distance - 150) < 1e-4f && std::abs(mcc.fov - 30) < 1e-4f);
    CHECK(std::abs(mcc.yaw - 180) < 1e-4f && std::abs(mcc.minDistance - 116) < 1e-4f && std::abs(mcc.maxDistance - 320) < 1e-4f);
    render::Camera mcam;
    mc.snapCamera(mcam, hero, 200, 120);
    CHECK(std::abs(mcam.distance - 150) < 0.01f && std::abs(mcam.fovY - 30 * kDeg) < 1e-4f);
    // without "fov" the client's lens and the engine clip planes stay
    game::DirectControls plain;
    plain.configure(Json::parse(R"({"directControl": {"camera": {"distance": 20, "smoothing": 0}}})"), r, rts);
    render::Camera pcam;
    const float fov0 = pcam.fovY;
    plain.snapCamera(pcam, hero, 200, 120);
    CHECK(pcam.fovY == fov0 && plain.fogScale() == 1 && pcam.zNear == 0.5f && pcam.zFar == 1000.0f && !pcam.ortho);
}
