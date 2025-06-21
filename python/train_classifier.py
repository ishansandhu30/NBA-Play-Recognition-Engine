#!/usr/bin/env python3
"""
train_classifier.py
Train a scikit-learn classifier on play features extracted from synthetic
NBA play-by-play data. Supports RandomForest and GradientBoosting.
"""

import argparse
import json
import sys
from pathlib import Path

import numpy as np
import pandas as pd
import joblib
from sklearn.ensemble import RandomForestClassifier, GradientBoostingClassifier
from sklearn.model_selection import train_test_split, cross_val_score
from sklearn.metrics import classification_report, confusion_matrix
from sklearn.preprocessing import LabelEncoder

# Play type mapping
PLAY_TYPES = {
    0: "PICK_AND_ROLL",
    1: "ISOLATION",
    2: "FAST_BREAK",
    3: "POST_UP",
    4: "SPOT_UP",
    5: "OFF_SCREEN",
    6: "TRANSITION",
    7: "HANDOFF_PLAY",
    8: "CUT_PLAY",
}

FEATURE_COLUMNS = [
    "num_passes", "num_dribbles", "num_screens", "num_shots",
    "num_drives", "num_cuts", "num_handoffs", "num_post_entries",
    "total_events", "possession_duration", "avg_time_between_events",
    "shot_clock_at_start", "shot_clock_at_end",
    "avg_ball_x", "avg_ball_y", "max_ball_speed", "total_distance",
    "paint_time_ratio", "three_pt_ratio", "period", "is_second_chance"
]


def load_data(csv_path: str) -> tuple:
    """Load training data from CSV."""
    df = pd.read_csv(csv_path)
    X = df[FEATURE_COLUMNS].values
    y = df["label"].values
    return X, y, df


def train_model(X_train, y_train, model_type="random_forest", **kwargs):
    """Train a classifier."""
    if model_type == "random_forest":
        model = RandomForestClassifier(
            n_estimators=kwargs.get("n_estimators", 200),
            max_depth=kwargs.get("max_depth", 15),
            min_samples_split=kwargs.get("min_samples_split", 5),
            min_samples_leaf=kwargs.get("min_samples_leaf", 2),
            random_state=42,
            n_jobs=-1
        )
    elif model_type == "gradient_boosting":
        model = GradientBoostingClassifier(
            n_estimators=kwargs.get("n_estimators", 200),
            max_depth=kwargs.get("max_depth", 6),
            learning_rate=kwargs.get("learning_rate", 0.1),
            min_samples_split=kwargs.get("min_samples_split", 5),
            random_state=42
        )
    else:
        raise ValueError(f"Unknown model type: {model_type}")

    model.fit(X_train, y_train)
    return model


def evaluate_model(model, X_test, y_test):
    """Evaluate model and print metrics."""
    y_pred = model.predict(X_test)

    # Map labels to names
    target_names = [PLAY_TYPES.get(i, f"UNKNOWN_{i}")
                    for i in sorted(set(y_test) | set(y_pred))]

    print("\n=== Classification Report ===")
    print(classification_report(y_test, y_pred, target_names=target_names,
                                zero_division=0))

    print("=== Confusion Matrix ===")
    cm = confusion_matrix(y_test, y_pred)
    print(cm)

    accuracy = (y_pred == y_test).mean()
    print(f"\nOverall Accuracy: {accuracy:.4f}")
    return accuracy


def feature_importance(model, feature_names):
    """Print feature importance ranking."""
    if hasattr(model, "feature_importances_"):
        importances = model.feature_importances_
        indices = np.argsort(importances)[::-1]
        print("\n=== Feature Importance ===")
        for rank, idx in enumerate(indices[:10], 1):
            print(f"  {rank}. {feature_names[idx]}: {importances[idx]:.4f}")


def main():
    parser = argparse.ArgumentParser(description="Train play type classifier")
    parser.add_argument("--data", type=str, default="data/training_data.csv",
                        help="Path to training CSV")
    parser.add_argument("--model-type", type=str, default="random_forest",
                        choices=["random_forest", "gradient_boosting"],
                        help="Classifier type")
    parser.add_argument("--output", type=str, default="data/play_classifier.joblib",
                        help="Output model path")
    parser.add_argument("--test-size", type=float, default=0.2,
                        help="Test split ratio")
    parser.add_argument("--cv-folds", type=int, default=5,
                        help="Cross-validation folds (0 to skip)")
    parser.add_argument("--n-estimators", type=int, default=200)
    parser.add_argument("--max-depth", type=int, default=15)
    args = parser.parse_args()

    # Generate data if it doesn't exist
    data_path = Path(args.data)
    if not data_path.exists():
        print(f"Training data not found at {data_path}. Generating...")
        sys.path.insert(0, str(Path(__file__).parent))
        from generate_data import generate_training_data
        import csv

        samples = generate_training_data(2000, seed=42)
        data_path.parent.mkdir(parents=True, exist_ok=True)
        fieldnames = list(samples[0].keys())
        with open(data_path, "w", newline="") as f:
            writer = csv.DictWriter(f, fieldnames=fieldnames)
            writer.writeheader()
            writer.writerows(samples)
        print(f"  Generated {len(samples)} samples.")

    print(f"Loading data from {data_path}...")
    X, y, df = load_data(str(data_path))
    print(f"  Samples: {len(X)}, Features: {X.shape[1]}")
    print(f"  Play types: {dict(zip(*np.unique(y, return_counts=True)))}")

    # Split
    X_train, X_test, y_train, y_test = train_test_split(
        X, y, test_size=args.test_size, random_state=42, stratify=y
    )
    print(f"  Train: {len(X_train)}, Test: {len(X_test)}")

    # Cross-validation
    if args.cv_folds > 0:
        print(f"\nRunning {args.cv_folds}-fold cross-validation...")
        temp_model = train_model(X_train, y_train, args.model_type,
                                  n_estimators=args.n_estimators,
                                  max_depth=args.max_depth)
        cv_scores = cross_val_score(temp_model, X_train, y_train,
                                     cv=args.cv_folds, scoring="accuracy")
        print(f"  CV Accuracy: {cv_scores.mean():.4f} (+/- {cv_scores.std()*2:.4f})")

    # Train final model
    print(f"\nTraining {args.model_type} classifier...")
    model = train_model(X_train, y_train, args.model_type,
                         n_estimators=args.n_estimators,
                         max_depth=args.max_depth)

    # Evaluate
    accuracy = evaluate_model(model, X_test, y_test)
    feature_importance(model, FEATURE_COLUMNS)

    # Save model
    output_path = Path(args.output)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    joblib.dump({
        "model": model,
        "feature_columns": FEATURE_COLUMNS,
        "play_types": PLAY_TYPES,
        "accuracy": accuracy,
        "model_type": args.model_type
    }, str(output_path))
    print(f"\nModel saved to {output_path}")

    # Also save model metadata as JSON for C++ interop
    meta_path = output_path.with_suffix(".json")
    with open(meta_path, "w") as f:
        json.dump({
            "feature_columns": FEATURE_COLUMNS,
            "play_types": PLAY_TYPES,
            "accuracy": float(accuracy),
            "model_type": args.model_type,
            "n_estimators": args.n_estimators,
            "max_depth": args.max_depth,
            "n_features": X.shape[1],
            "n_classes": len(set(y))
        }, f, indent=2)
    print(f"Model metadata saved to {meta_path}")


if __name__ == "__main__":
    main()
