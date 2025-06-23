#!/usr/bin/env python3
"""
model_export.py
Export trained scikit-learn model weights into a C++-readable format.
Extracts decision tree structures from ensemble models (RandomForest,
GradientBoosting) and writes them as JSON for lightweight C++ inference.
"""

import argparse
import json
import sys
from pathlib import Path

import numpy as np
import joblib


def export_tree(tree, feature_names):
    """Export a single decision tree as a JSON-serializable dict."""
    tree_ = tree.tree_
    nodes = []

    for i in range(tree_.node_count):
        node = {
            "id": i,
            "feature": (feature_names[tree_.feature[i]]
                        if tree_.feature[i] >= 0 else "leaf"),
            "threshold": float(tree_.threshold[i]),
            "left_child": int(tree_.children_left[i]),
            "right_child": int(tree_.children_right[i]),
            "value": tree_.value[i].flatten().tolist(),
            "n_samples": int(tree_.n_node_samples[i]),
            "impurity": float(tree_.impurity[i])
        }

        # For leaf nodes, compute the predicted class
        if tree_.children_left[i] == -1:  # leaf
            node["predicted_class"] = int(np.argmax(tree_.value[i]))
            node["class_probabilities"] = (
                tree_.value[i].flatten() / tree_.value[i].sum()
            ).tolist()

        nodes.append(node)

    return {
        "n_nodes": tree_.node_count,
        "max_depth": int(tree_.max_depth),
        "n_features": int(tree_.n_features),
        "nodes": nodes
    }


def export_random_forest(model_data, output_path):
    """Export a RandomForest model."""
    model = model_data["model"]
    feature_names = model_data["feature_columns"]

    exported = {
        "model_type": "random_forest",
        "n_estimators": len(model.estimators_),
        "n_classes": model.n_classes_,
        "classes": model.classes_.tolist(),
        "feature_names": feature_names,
        "trees": []
    }

    for i, estimator in enumerate(model.estimators_):
        tree_data = export_tree(estimator, feature_names)
        tree_data["tree_index"] = i
        exported["trees"].append(tree_data)

    with open(output_path, "w") as f:
        json.dump(exported, f, indent=1)

    print(f"Exported RandomForest ({len(model.estimators_)} trees) to {output_path}")
    print(f"  File size: {Path(output_path).stat().st_size / 1024:.1f} KB")


def export_gradient_boosting(model_data, output_path):
    """Export a GradientBoosting model."""
    model = model_data["model"]
    feature_names = model_data["feature_columns"]

    exported = {
        "model_type": "gradient_boosting",
        "n_estimators": model.n_estimators_,
        "learning_rate": model.learning_rate,
        "n_classes": model.n_classes_,
        "classes": model.classes_.tolist(),
        "feature_names": feature_names,
        "init_prediction": model.init_.class_prior_.tolist()
                           if hasattr(model.init_, "class_prior_") else [0.0],
        "stages": []
    }

    for stage_idx in range(model.n_estimators_):
        stage_trees = []
        for class_idx in range(model.estimators_.shape[1]):
            tree = model.estimators_[stage_idx, class_idx]
            tree_data = export_tree(tree, feature_names)
            tree_data["class_index"] = class_idx
            stage_trees.append(tree_data)
        exported["stages"].append({
            "stage_index": stage_idx,
            "trees": stage_trees
        })

    with open(output_path, "w") as f:
        json.dump(exported, f, indent=1)

    print(f"Exported GradientBoosting ({model.n_estimators_} stages) to {output_path}")
    print(f"  File size: {Path(output_path).stat().st_size / 1024:.1f} KB")


def export_simplified_weights(model_data, output_path):
    """Export a simplified weight representation for fast C++ inference.

    For RandomForest: exports per-tree leaf predictions as a lookup table.
    This allows very fast inference by traversing trees and looking up
    pre-computed class probabilities at each leaf.
    """
    model = model_data["model"]
    feature_names = model_data["feature_columns"]

    simplified = {
        "model_type": model_data.get("model_type", "random_forest"),
        "n_features": len(feature_names),
        "feature_names": feature_names,
        "play_types": model_data.get("play_types", {}),
        "n_classes": int(model.n_classes_),
        "trees": []
    }

    for estimator in model.estimators_:
        tree_ = estimator.tree_
        tree_info = {
            "feature_indices": tree_.feature.tolist(),
            "thresholds": [float(t) for t in tree_.threshold],
            "left_children": tree_.children_left.tolist(),
            "right_children": tree_.children_right.tolist(),
            "leaf_values": []
        }

        for i in range(tree_.node_count):
            if tree_.children_left[i] == -1:  # leaf
                probs = (tree_.value[i].flatten() / tree_.value[i].sum()).tolist()
                tree_info["leaf_values"].append({
                    "node_id": i,
                    "probabilities": probs,
                    "predicted_class": int(np.argmax(tree_.value[i]))
                })

        simplified["trees"].append(tree_info)

    with open(output_path, "w") as f:
        json.dump(simplified, f, indent=1)

    print(f"Exported simplified weights to {output_path}")
    print(f"  File size: {Path(output_path).stat().st_size / 1024:.1f} KB")


def main():
    parser = argparse.ArgumentParser(description="Export model for C++ inference")
    parser.add_argument("--model", type=str, default="data/play_classifier.joblib",
                        help="Path to trained model")
    parser.add_argument("--output", type=str, default="data/model_weights.json",
                        help="Output JSON path")
    parser.add_argument("--format", type=str, default="simplified",
                        choices=["full", "simplified"],
                        help="Export format")
    args = parser.parse_args()

    model_path = Path(args.model)
    if not model_path.exists():
        print(f"Error: Model file not found at {model_path}")
        print("Run train_classifier.py first to train a model.")
        sys.exit(1)

    print(f"Loading model from {model_path}...")
    model_data = joblib.load(str(model_path))

    model = model_data["model"]
    model_type = model_data.get("model_type", "unknown")
    print(f"  Model type: {model_type}")
    print(f"  Accuracy: {model_data.get('accuracy', 'N/A')}")

    output_path = Path(args.output)
    output_path.parent.mkdir(parents=True, exist_ok=True)

    if args.format == "simplified":
        if hasattr(model, "estimators_") and not hasattr(model, "estimators_"):
            print("Simplified format only supports ensemble models (RF/GB).")
            sys.exit(1)
        export_simplified_weights(model_data, str(output_path))
    else:
        if model_type == "random_forest":
            export_random_forest(model_data, str(output_path))
        elif model_type == "gradient_boosting":
            export_gradient_boosting(model_data, str(output_path))
        else:
            print(f"Unsupported model type: {model_type}")
            sys.exit(1)

    print("\nExport complete. Use the JSON file for C++ inference.")


if __name__ == "__main__":
    main()
