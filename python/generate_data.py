#!/usr/bin/env python3
"""
generate_data.py
Generate realistic synthetic NBA play-by-play data with labeled play types.
Each possession is a sequence of events that represents a specific offensive action.
"""

import json
import random
import argparse
from pathlib import Path

# Court dimensions (feet)
COURT_LENGTH = 94.0
COURT_WIDTH = 50.0
BASKET_X = 5.25
BASKET_Y = 25.0
THREE_PT_DIST = 23.75

TEAM_HOME = 1610612744  # Warriors-style ID
TEAM_AWAY = 1610612747  # Lakers-style ID

HOME_PLAYERS = [101, 102, 103, 104, 105]
AWAY_PLAYERS = [201, 202, 203, 204, 205]


def rand_pos(x_range=(10, 84), y_range=(5, 45)):
    """Random court position."""
    return {"x": round(random.uniform(*x_range), 1),
            "y": round(random.uniform(*y_range), 1)}


def paint_pos():
    """Position in the paint."""
    return {"x": round(random.uniform(2, 12), 1),
            "y": round(random.uniform(19, 31), 1)}


def three_pt_pos():
    """Position beyond the three-point line."""
    import math
    angle = random.uniform(-math.pi / 3, math.pi / 3)
    dist = random.uniform(24, 28)
    return {"x": round(BASKET_X + dist * math.cos(angle), 1),
            "y": round(BASKET_Y + dist * math.sin(angle), 1)}


def mid_range_pos():
    """Position in mid-range."""
    return {"x": round(random.uniform(12, 25), 1),
            "y": round(random.uniform(10, 40), 1)}


def generate_pick_and_roll(event_id, game_clock, period, team, players):
    """Generate a pick-and-roll possession."""
    events = []
    handler = random.choice(players[:2])  # guard
    screener = random.choice(players[3:])  # big
    clock = game_clock

    # Inbound / bring ball up
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": 24.0, "event_type": "DRIBBLE", "player_id": handler,
        "team_id": team, "position": rand_pos((60, 80), (20, 30)),
        "description": "Ball handler brings ball up court"
    })
    event_id += 1; clock -= random.uniform(1.5, 3.0)

    # Screen set
    screen_pos = rand_pos((25, 40), (18, 32))
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": "SCREEN", "player_id": screener,
        "team_id": team, "position": screen_pos,
        "description": f"Screen set by player {screener}"
    })
    event_id += 1; clock -= random.uniform(0.5, 1.5)

    # Dribble off screen
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": "DRIVE", "player_id": handler,
        "team_id": team, "position": {"x": screen_pos["x"] - random.uniform(3, 8),
                                       "y": screen_pos["y"] + random.uniform(-5, 5)},
        "description": "Handler drives off screen"
    })
    event_id += 1; clock -= random.uniform(0.5, 1.5)

    # Finish: shot or pass
    if random.random() < 0.6:
        shot_type = random.choice(["MADE_SHOT", "MISSED_SHOT"])
        events.append({
            "event_id": event_id, "game_clock": round(clock, 1), "period": period,
            "shot_clock": round(24 - (game_clock - clock), 1),
            "event_type": shot_type, "player_id": handler,
            "team_id": team, "position": mid_range_pos(),
            "description": "Pull-up jumper off pick"
        })
    else:
        events.append({
            "event_id": event_id, "game_clock": round(clock, 1), "period": period,
            "shot_clock": round(24 - (game_clock - clock), 1),
            "event_type": "PASS", "player_id": handler,
            "team_id": team, "position": mid_range_pos(),
            "description": "Pass to rolling big"
        })
        event_id += 1; clock -= random.uniform(0.5, 1.0)
        shot_type = random.choice(["MADE_SHOT", "MISSED_SHOT"])
        events.append({
            "event_id": event_id, "game_clock": round(clock, 1), "period": period,
            "shot_clock": round(24 - (game_clock - clock), 1),
            "event_type": shot_type, "player_id": screener,
            "team_id": team, "position": paint_pos(),
            "description": "Roll man finishes at rim"
        })

    return events, "PICK_AND_ROLL"


def generate_isolation(event_id, game_clock, period, team, players):
    """Generate an isolation possession."""
    events = []
    iso_player = random.choice(players[:3])
    clock = game_clock

    for i in range(random.randint(3, 6)):
        events.append({
            "event_id": event_id, "game_clock": round(clock, 1), "period": period,
            "shot_clock": round(24 - (game_clock - clock), 1),
            "event_type": random.choice(["DRIBBLE", "DRIBBLE", "DRIVE"]),
            "player_id": iso_player, "team_id": team,
            "position": rand_pos((20, 45), (15, 35)),
            "description": "Isolation moves"
        })
        event_id += 1; clock -= random.uniform(0.8, 2.0)

    shot_type = random.choice(["MADE_SHOT", "MISSED_SHOT"])
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": shot_type, "player_id": iso_player,
        "team_id": team, "position": mid_range_pos(),
        "description": "Isolation shot"
    })

    return events, "ISOLATION"


def generate_fast_break(event_id, game_clock, period, team, players,
                        other_team, other_players):
    """Generate a fast break possession."""
    events = []
    clock = game_clock

    # Trigger: steal or defensive rebound
    trigger_player = random.choice(players)
    trigger_type = random.choice(["STEAL", "REBOUND"])
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": 24.0, "event_type": trigger_type,
        "player_id": trigger_player, "team_id": team,
        "position": rand_pos((70, 90), (15, 35)),
        "description": f"Fast break starts with {trigger_type.lower()}"
    })
    event_id += 1; clock -= random.uniform(0.5, 1.5)

    # Rapid advancement
    runner = random.choice(players[:3])
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": "DRIBBLE", "player_id": runner,
        "team_id": team, "position": rand_pos((40, 60), (20, 30)),
        "description": "Pushing ball in transition"
    })
    event_id += 1; clock -= random.uniform(1.0, 2.0)

    # Quick finish
    shot_type = random.choice(["MADE_SHOT", "MISSED_SHOT", "MADE_SHOT"])
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": shot_type, "player_id": runner,
        "team_id": team, "position": paint_pos(),
        "description": "Fast break layup"
    })

    return events, "FAST_BREAK"


def generate_post_up(event_id, game_clock, period, team, players):
    """Generate a post-up possession."""
    events = []
    post_player = random.choice(players[3:])
    passer = random.choice(players[:3])
    clock = game_clock

    # Entry pass
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": "POST_ENTRY", "player_id": passer,
        "team_id": team, "position": rand_pos((15, 25), (10, 20)),
        "description": "Entry pass to post"
    })
    event_id += 1; clock -= random.uniform(1.0, 2.0)

    # Post moves
    for _ in range(random.randint(1, 3)):
        events.append({
            "event_id": event_id, "game_clock": round(clock, 1), "period": period,
            "shot_clock": round(24 - (game_clock - clock), 1),
            "event_type": "DRIBBLE", "player_id": post_player,
            "team_id": team, "position": paint_pos(),
            "description": "Post dribble move"
        })
        event_id += 1; clock -= random.uniform(0.5, 1.5)

    # Finish
    shot_type = random.choice(["MADE_SHOT", "MISSED_SHOT"])
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": shot_type, "player_id": post_player,
        "team_id": team, "position": paint_pos(),
        "description": "Post-up hook shot"
    })

    return events, "POST_UP"


def generate_spot_up(event_id, game_clock, period, team, players):
    """Generate a spot-up (catch-and-shoot) possession."""
    events = []
    passer = random.choice(players[:3])
    shooter = random.choice(players[1:4])
    clock = game_clock

    # Ball movement
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": "PASS", "player_id": passer,
        "team_id": team, "position": rand_pos((30, 50), (15, 35)),
        "description": "Swing pass"
    })
    event_id += 1; clock -= random.uniform(0.5, 1.5)

    if random.random() < 0.4:
        events.append({
            "event_id": event_id, "game_clock": round(clock, 1), "period": period,
            "shot_clock": round(24 - (game_clock - clock), 1),
            "event_type": "PASS", "player_id": random.choice(players),
            "team_id": team, "position": rand_pos((25, 40), (10, 40)),
            "description": "Extra pass"
        })
        event_id += 1; clock -= random.uniform(0.5, 1.0)

    # Catch-and-shoot
    shot_type = random.choice(["MADE_SHOT", "MISSED_SHOT"])
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": shot_type, "player_id": shooter,
        "team_id": team, "position": three_pt_pos(),
        "description": "Catch-and-shoot three"
    })

    return events, "SPOT_UP"


def generate_off_screen(event_id, game_clock, period, team, players):
    """Generate an off-screen play."""
    events = []
    screener = random.choice(players[3:])
    shooter = random.choice(players[1:3])
    passer = players[0]
    clock = game_clock

    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": "SCREEN", "player_id": screener,
        "team_id": team, "position": rand_pos((20, 35), (15, 35)),
        "description": "Off-ball screen"
    })
    event_id += 1; clock -= random.uniform(0.5, 1.5)

    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": "PASS", "player_id": passer,
        "team_id": team, "position": rand_pos((30, 50), (20, 30)),
        "description": "Pass to shooter coming off screen"
    })
    event_id += 1; clock -= random.uniform(0.3, 1.0)

    shot_type = random.choice(["MADE_SHOT", "MISSED_SHOT"])
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": shot_type, "player_id": shooter,
        "team_id": team, "position": three_pt_pos() if random.random() < 0.6 else mid_range_pos(),
        "description": "Shot off screen"
    })

    return events, "OFF_SCREEN"


def generate_handoff_play(event_id, game_clock, period, team, players):
    """Generate a handoff play."""
    events = []
    handler = random.choice(players[:2])
    big = random.choice(players[3:])
    clock = game_clock

    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": "HANDOFF", "player_id": big,
        "team_id": team, "position": rand_pos((25, 40), (18, 32)),
        "description": "Dribble handoff"
    })
    event_id += 1; clock -= random.uniform(0.5, 1.5)

    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": "DRIVE", "player_id": handler,
        "team_id": team, "position": rand_pos((18, 30), (15, 35)),
        "description": "Drive off handoff"
    })
    event_id += 1; clock -= random.uniform(0.5, 1.5)

    shot_type = random.choice(["MADE_SHOT", "MISSED_SHOT"])
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": shot_type, "player_id": handler,
        "team_id": team, "position": mid_range_pos(),
        "description": "Floater off handoff"
    })

    return events, "HANDOFF_PLAY"


def generate_cut_play(event_id, game_clock, period, team, players):
    """Generate a cut play."""
    events = []
    cutter = random.choice(players[2:4])
    passer = random.choice(players[:2])
    clock = game_clock

    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": "CUT", "player_id": cutter,
        "team_id": team, "position": rand_pos((15, 30), (15, 35)),
        "description": "Backdoor cut"
    })
    event_id += 1; clock -= random.uniform(0.5, 1.0)

    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": "PASS", "player_id": passer,
        "team_id": team, "position": rand_pos((30, 45), (20, 30)),
        "description": "Feed to cutter"
    })
    event_id += 1; clock -= random.uniform(0.3, 0.8)

    shot_type = random.choice(["MADE_SHOT", "MISSED_SHOT"])
    events.append({
        "event_id": event_id, "game_clock": round(clock, 1), "period": period,
        "shot_clock": round(24 - (game_clock - clock), 1),
        "event_type": shot_type, "player_id": cutter,
        "team_id": team, "position": paint_pos(),
        "description": "Layup on cut"
    })

    return events, "CUT_PLAY"


# Map play type name to generator + label index
PLAY_GENERATORS = {
    "PICK_AND_ROLL": (generate_pick_and_roll, 0),
    "ISOLATION":     (generate_isolation, 1),
    "FAST_BREAK":    (generate_fast_break, 2),
    "POST_UP":       (generate_post_up, 3),
    "SPOT_UP":       (generate_spot_up, 4),
    "OFF_SCREEN":    (generate_off_screen, 5),
    "HANDOFF_PLAY":  (generate_handoff_play, 7),
    "CUT_PLAY":      (generate_cut_play, 8),
}


def generate_game(num_possessions=80, seed=42):
    """Generate a full synthetic game."""
    random.seed(seed)
    events = []
    labels = []
    event_id = 1
    game_clock = 720.0  # 12 minutes
    period = 1

    # Period start
    events.append({
        "event_id": event_id, "game_clock": 720.0, "period": 1,
        "shot_clock": 24.0, "event_type": "PERIOD_START",
        "player_id": 0, "team_id": 0,
        "position": {"x": 47.0, "y": 25.0},
        "description": "Start of period 1"
    })
    event_id += 1

    for poss_num in range(num_possessions):
        # Alternate teams roughly
        if poss_num % 2 == 0:
            team, players = TEAM_HOME, HOME_PLAYERS
            other_team, other_players = TEAM_AWAY, AWAY_PLAYERS
        else:
            team, players = TEAM_AWAY, AWAY_PLAYERS
            other_team, other_players = TEAM_HOME, HOME_PLAYERS

        # Pick a play type
        play_name = random.choice(list(PLAY_GENERATORS.keys()))
        gen_func, label_idx = PLAY_GENERATORS[play_name]

        # Generate events
        if play_name == "FAST_BREAK":
            poss_events, label = gen_func(
                event_id, game_clock, period, team, players,
                other_team, other_players)
        else:
            poss_events, label = gen_func(
                event_id, game_clock, period, team, players)

        events.extend(poss_events)
        labels.append({"possession": poss_num, "play_type": label, "label_idx": label_idx})

        event_id = events[-1]["event_id"] + 1
        game_clock -= random.uniform(6, 18)

        # Period transitions
        if game_clock <= 0:
            period += 1
            if period > 4:
                break
            game_clock = 720.0
            events.append({
                "event_id": event_id, "game_clock": 720.0, "period": period,
                "shot_clock": 24.0, "event_type": "PERIOD_START",
                "player_id": 0, "team_id": 0,
                "position": {"x": 47.0, "y": 25.0},
                "description": f"Start of period {period}"
            })
            event_id += 1

        # Add a possession-ending event
        end_type = random.choice(["REBOUND", "TURNOVER", "INBOUND"])
        end_team = other_team if end_type != "INBOUND" else team
        events.append({
            "event_id": event_id, "game_clock": round(game_clock, 1),
            "period": period, "shot_clock": 24.0,
            "event_type": end_type, "player_id": random.choice(other_players),
            "team_id": end_team,
            "position": rand_pos(),
            "description": "Possession change"
        })
        event_id += 1

    return {
        "game_info": {
            "home_team": TEAM_HOME,
            "away_team": TEAM_AWAY,
            "date": "2025-01-15",
            "arena": "Synthetic Arena"
        },
        "events": events,
        "labels": labels
    }


def generate_training_data(num_samples=2000, seed=42):
    """Generate labeled training data as feature vectors."""
    random.seed(seed)
    samples = []
    event_id = 1

    for i in range(num_samples):
        play_name = random.choice(list(PLAY_GENERATORS.keys()))
        gen_func, label_idx = PLAY_GENERATORS[play_name]

        team = random.choice([TEAM_HOME, TEAM_AWAY])
        players = HOME_PLAYERS if team == TEAM_HOME else AWAY_PLAYERS
        other_team = TEAM_AWAY if team == TEAM_HOME else TEAM_HOME
        other_players = AWAY_PLAYERS if team == TEAM_HOME else HOME_PLAYERS
        game_clock = random.uniform(30, 700)
        period = random.randint(1, 4)

        if play_name == "FAST_BREAK":
            poss_events, label = gen_func(
                event_id, game_clock, period, team, players,
                other_team, other_players)
        else:
            poss_events, label = gen_func(
                event_id, game_clock, period, team, players)

        # Extract simple features
        num_passes = sum(1 for e in poss_events if e["event_type"] == "PASS")
        num_dribbles = sum(1 for e in poss_events if e["event_type"] == "DRIBBLE")
        num_screens = sum(1 for e in poss_events if e["event_type"] == "SCREEN")
        num_shots = sum(1 for e in poss_events if e["event_type"] in
                        ("SHOT", "MADE_SHOT", "MISSED_SHOT"))
        num_drives = sum(1 for e in poss_events if e["event_type"] == "DRIVE")
        num_cuts = sum(1 for e in poss_events if e["event_type"] == "CUT")
        num_handoffs = sum(1 for e in poss_events if e["event_type"] == "HANDOFF")
        num_post_entries = sum(1 for e in poss_events if e["event_type"] == "POST_ENTRY")

        positions = [e["position"] for e in poss_events]
        avg_x = sum(p["x"] for p in positions) / len(positions)
        avg_y = sum(p["y"] for p in positions) / len(positions)

        total_dist = 0
        for j in range(1, len(positions)):
            dx = positions[j]["x"] - positions[j-1]["x"]
            dy = positions[j]["y"] - positions[j-1]["y"]
            total_dist += (dx*dx + dy*dy) ** 0.5

        clocks = [e["game_clock"] for e in poss_events]
        duration = max(clocks) - min(clocks) if len(clocks) > 1 else 0

        paint_count = sum(1 for p in positions
                          if abs(p["x"] - 5.25) < 8 and abs(p["y"] - 25) < 8)
        paint_ratio = paint_count / len(positions) if positions else 0

        three_count = sum(1 for p in positions
                          if ((p["x"]-5.25)**2 + (p["y"]-25)**2)**0.5 > 23.75)
        three_ratio = three_count / len(positions) if positions else 0

        samples.append({
            "num_passes": num_passes,
            "num_dribbles": num_dribbles,
            "num_screens": num_screens,
            "num_shots": num_shots,
            "num_drives": num_drives,
            "num_cuts": num_cuts,
            "num_handoffs": num_handoffs,
            "num_post_entries": num_post_entries,
            "total_events": len(poss_events),
            "possession_duration": round(duration, 2),
            "avg_time_between_events": round(duration / max(len(poss_events)-1, 1), 2),
            "shot_clock_at_start": 24.0,
            "shot_clock_at_end": round(24 - duration, 1),
            "avg_ball_x": round(avg_x, 1),
            "avg_ball_y": round(avg_y, 1),
            "max_ball_speed": round(total_dist / max(duration, 0.1), 1),
            "total_distance": round(total_dist, 1),
            "paint_time_ratio": round(paint_ratio, 3),
            "three_pt_ratio": round(three_ratio, 3),
            "period": period,
            "is_second_chance": 0,
            "label": label_idx,
            "play_type": play_name
        })

        event_id += len(poss_events) + 1

    return samples


def main():
    parser = argparse.ArgumentParser(description="Generate synthetic NBA data")
    parser.add_argument("--game", action="store_true",
                        help="Generate a sample game JSON")
    parser.add_argument("--training", action="store_true",
                        help="Generate training data CSV")
    parser.add_argument("--num-possessions", type=int, default=80,
                        help="Number of possessions in sample game")
    parser.add_argument("--num-samples", type=int, default=2000,
                        help="Number of training samples")
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--output-dir", type=str, default="data")
    args = parser.parse_args()

    output_dir = Path(args.output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)

    if args.game or (not args.game and not args.training):
        print(f"Generating sample game with {args.num_possessions} possessions...")
        game = generate_game(args.num_possessions, args.seed)
        out_path = output_dir / "sample_game.json"
        with open(out_path, "w") as f:
            json.dump(game, f, indent=2)
        print(f"  Wrote {len(game['events'])} events to {out_path}")

    if args.training or (not args.game and not args.training):
        print(f"Generating {args.num_samples} training samples...")
        samples = generate_training_data(args.num_samples, args.seed)
        import csv
        out_path = output_dir / "training_data.csv"
        if samples:
            fieldnames = list(samples[0].keys())
            with open(out_path, "w", newline="") as f:
                writer = csv.DictWriter(f, fieldnames=fieldnames)
                writer.writeheader()
                writer.writerows(samples)
            print(f"  Wrote {len(samples)} samples to {out_path}")

    print("Done.")


if __name__ == "__main__":
    main()
