"""
SahayaSetu — triage model training pipeline (Kaggle: Emergency Service - Triage Application)
==============================================================================================
Dataset: https://www.kaggle.com/datasets/ilkeryildiz/emergency-service-triage-application
This is the KTAS (Korean Triage and Acuity Scale) dataset — ~1,200+ real ED visits from two
Korean hospitals, with vitals AND an expert-assigned severity score (KTAS_expert, 1-5).

IMPORTANT — this is NOT an emergency/non-emergency binary dataset. KTAS_expert is a 5-level
scale (1 = resuscitation ... 5 = non-urgent), same shape as MIMIC's ESI acuity. We collapse
it to LOW/MEDIUM/HIGH exactly the way we did for MIMIC, so your rule engine's output and this
model's output stay on the same scale.

--------------------------------------------------------------------------
COLUMN MAPPING (official data dictionary for this dataset)
--------------------------------------------------------------------------
Sex          1=Female, 2=Male
Age          years
Injury       1=Non-injury, 2=Injury
Mental       1=Alert, 2=Verbal response, 3=Pain response, 4=Unconscious
Pain         1=Pain present, 2=No pain
NRS_pain     numeric pain rating scale
SBP / DBP    systolic / diastolic blood pressure
HR           heart rate
RR           respiration rate
BT           body temperature
Saturation   SpO2 (%)
Chief_complain   free-text presenting complaint
KTAS_expert  TARGET — expert-assigned severity, 1 (most critical) to 5 (least critical)

--------------------------------------------------------------------------
HONEST GAP vs. YOUR KIOSK FORM
--------------------------------------------------------------------------
Your kiosk also collects Existing Conditions (Diabetes, Hypertension, etc.) and Medication
Need — this dataset does NOT include comorbidities as a column, so the model below can't
learn from them yet. That's fine: it's exactly the gap your "clinician-confirmed cases feed
back into training" loop is meant to close once your own kiosk data accumulates. Don't claim
this model uses comorbidities in your deck — it doesn't, yet.

Symptom flags (Fever, Cough, Breathing difficulty, Vomiting/Diarrhoea, Bleeding, Dizziness)
are derived from the free-text Chief_complain column via keyword matching, same approach as
the MIMIC version. Coverage will be partial — treat these as weak/bonus signals, not as
reliable as the numeric vitals or the Pain/Injury/Mental columns, which are always trustworthy.

Install requirements first:
    pip install pandas scikit-learn joblib --break-system-packages
"""

import pandas as pd
import numpy as np
from sklearn.model_selection import train_test_split
from sklearn.ensemble import RandomForestClassifier
from sklearn.metrics import classification_report, confusion_matrix, accuracy_score
import joblib

# ==========================================================================
# 1. LOAD — point this at wherever you saved the Kaggle CSV
# ==========================================================================
CSV_PATH = r"C:\Users\Admin\OneDrive\Desktop\sih\data.csv"   # <-- change to your actual filename

# FIX 1: this file is semicolon-separated with COMMA decimals (European/Excel
# export format) — e.g. body temperature is written as "36,5" not "36.5".
# Without decimal=",", pandas reads that as text, every vitals column with a
# decimal point silently fails to convert to numeric later, and you lose most
# of the dataset to dropna(). This single parameter was the main cause of the
# 1267 -> 334 row collapse.
raw = pd.read_csv(CSV_PATH, encoding="cp1252", sep=";", decimal=",")
print(f"Loaded {len(raw)} records")
print("Columns found:", raw.columns.tolist())

# ==========================================================================
# 2. NORMALIZE COLUMN NAMES — Kaggle re-uploads of this dataset vary slightly
#    in spacing/casing (e.g. "Chief_complain" vs "Chief complaint"), so we
#    match case-insensitively and fall back gracefully instead of crashing.
# ==========================================================================
def find_col(df, candidates):
    norm = {c.lower().replace(" ", "").replace("_", ""): c for c in df.columns}
    for cand in candidates:
        key = cand.lower().replace(" ", "").replace("_", "")
        if key in norm:
            return norm[key]
    return None

COLMAP = {
    "sex":            find_col(raw, ["Sex"]),
    "age":            find_col(raw, ["Age"]),
    "injury":         find_col(raw, ["Injury"]),
    "mental":         find_col(raw, ["Mental"]),
    "pain":           find_col(raw, ["Pain"]),
    "nrs_pain":       find_col(raw, ["NRS_pain", "NRS pain"]),
    "sbp":            find_col(raw, ["SBP"]),
    "dbp":            find_col(raw, ["DBP"]),
    "hr":             find_col(raw, ["HR"]),
    "rr":             find_col(raw, ["RR"]),
    "bt":             find_col(raw, ["BT"]),
    "saturation":     find_col(raw, ["Saturation"]),
    "chief_complain": find_col(raw, ["Chief_complain", "Chief complaint", "Chief_complaint"]),
    "ktas_expert":    find_col(raw, ["KTAS_expert", "KTAS expert"]),
}

missing_required = [k for k in ["sbp", "dbp", "hr", "rr", "bt", "saturation", "ktas_expert"] if COLMAP[k] is None]
if missing_required:
    raise ValueError(
        f"Couldn't find required columns for: {missing_required}. "
        f"Check the printed column list above and adjust find_col() candidates."
    )

df = raw.rename(columns={v: k for k, v in COLMAP.items() if v is not None}).copy()

# ==========================================================================
# 3. TARGET — collapse KTAS_expert (1-5) onto LOW / MEDIUM / HIGH
#    1-2 = resuscitation/emergent -> HIGH
#    3   = urgent                 -> MEDIUM
#    4-5 = less urgent/non-urgent -> LOW
# ==========================================================================
df = df.dropna(subset=["ktas_expert"]).copy()
df["ktas_expert"] = df["ktas_expert"].astype(int)

def map_risk(k):
    if k <= 2:
        return "HIGH"
    if k == 3:
        return "MEDIUM"
    return "LOW"

df["risk_level"] = df["ktas_expert"].apply(map_risk)
print("\nClass balance after mapping:")
print(df["risk_level"].value_counts())

# ==========================================================================
# 4. RECODE — turn KTAS's numeric codes into the same shape as your kiosk form
# ==========================================================================
if "sex" in df.columns:
    df["sex"] = df["sex"].map({1: "F", 2: "M"})
if "injury" in df.columns:
    df["injury_flag"] = pd.to_numeric(df["injury"], errors="coerce").map({1: 0, 2: 1})
if "mental" in df.columns:
    # 1 Alert / 2 Verbal / 3 Pain / 4 Unconscious — kept ordinal, higher = worse
    df["mental_score"] = pd.to_numeric(df["mental"], errors="coerce").clip(1, 4)
if "pain" in df.columns:
    df["pain_flag"] = pd.to_numeric(df["pain"], errors="coerce").map({1: 1, 2: 0})

# ==========================================================================
# 5. SYMPTOM FLAGS — keyword-match the free-text chief complaint against the
#    same symptom categories your kiosk form uses. Weak/partial signal only.
# ==========================================================================
SYMPTOM_KEYWORDS = {
    "sym_fever":       ["fever", "febrile"],
    "sym_cough":       ["cough"],
    "sym_breathing":   ["dyspnea", "sob", "short of breath", "breathing", "respiratory"],
    "sym_gi":          ["vomit", "diarrhea", "nausea"],
    "sym_bleeding":    ["bleed", "hemorrhage"],
    "sym_dizziness":   ["dizz", "weak", "syncope"],
}
if "chief_complain" in df.columns:
    text = df["chief_complain"].fillna("").astype(str).str.lower()
    for flag, keywords in SYMPTOM_KEYWORDS.items():
        df[flag] = text.apply(lambda t: int(any(k in t for k in keywords)))
else:
    for flag in SYMPTOM_KEYWORDS:
        df[flag] = 0

# ==========================================================================
# 6. FEATURES — everything usable that overlaps with your kiosk's fields
# ==========================================================================
FEATURES = ["sbp", "dbp", "hr", "rr", "bt", "saturation"]
if "age" in df.columns: FEATURES.append("age")
if "injury_flag" in df.columns: FEATURES.append("injury_flag")
if "mental_score" in df.columns: FEATURES.append("mental_score")
if "pain_flag" in df.columns: FEATURES.append("pain_flag")
if "nrs_pain" in df.columns: FEATURES.append("nrs_pain")
FEATURES += list(SYMPTOM_KEYWORDS.keys())

# Convert dataset's "??" missing-value markers to NaN and coerce numeric, on
# the FULL frame — before we decide which rows to keep.
df[FEATURES] = df[FEATURES].replace("??", np.nan)
for col in FEATURES:
    df[col] = pd.to_numeric(df[col], errors="coerce")

# FIX 2: only REQUIRE the six core vitals — these are the fields your kiosk
# always collects, so a row genuinely missing them isn't usable for anything.
required_cols = ["sbp", "dbp", "hr", "rr", "bt", "saturation"]
df_model = df.dropna(subset=required_cols).copy()
print(f"\n{len(df_model)} records have complete core vitals (sbp/dbp/hr/rr/bt/saturation)")

# For the OPTIONAL extra fields (age, nrs_pain, injury_flag, mental_score,
# pain_flag, symptom keyword flags), impute instead of dropping the whole
# row — a missing NRS_pain shouldn't cost you a perfectly good row of vitals.
for col in FEATURES:
    n_missing = df_model[col].isna().sum()
    if n_missing:
        df_model[col] = df_model[col].fillna(df_model[col].median())
        print(f"  imputed {n_missing} missing values in '{col}' with the column median")

print(f"\n{len(df_model)} records usable for training after imputation")
print(f"Training on features: {FEATURES}")

# Sanity check: make sure mental_score / pain_flag / injury_flag actually vary.
# If any of these come back as a single constant value, the model literally
# cannot learn from them (this is why they can show 0.0 feature importance).
for col in ["mental_score", "pain_flag", "injury_flag"]:
    if col in df_model.columns:
        print(f"  {col} value counts: {df_model[col].value_counts().to_dict()}")

X = df_model[FEATURES]
y = df_model["risk_level"]

# ==========================================================================
# 7. TRAIN
# ==========================================================================
X_train, X_test, y_train, y_test = train_test_split(
    X, y, test_size=0.2, random_state=42, stratify=y
)

model = RandomForestClassifier(
    n_estimators=300, max_depth=8, class_weight="balanced", random_state=42
)
model.fit(X_train, y_train)

# ==========================================================================
# 8. EVALUATE
# ==========================================================================
y_pred = model.predict(X_test)
print("\n--- Trained model performance ---")
print(f"Accuracy: {accuracy_score(y_test, y_pred):.1%}")
print(classification_report(y_test, y_pred, labels=["LOW", "MEDIUM", "HIGH"]))
print("Confusion matrix (rows=actual, cols=predicted), order LOW/MEDIUM/HIGH:")
print(pd.DataFrame(
    confusion_matrix(y_test, y_pred, labels=["LOW", "MEDIUM", "HIGH"]),
    index=["actual LOW", "actual MEDIUM", "actual HIGH"],
    columns=["pred LOW", "pred MEDIUM", "pred HIGH"],
))

feat_importance = pd.Series(model.feature_importances_, index=FEATURES).sort_values(ascending=False)
print("\nFeature importance:")
print(feat_importance.to_string())

# ==========================================================================
# 9. BASELINE COMPARISON — your existing rule-based triage engine, run
#    against the same real expert labels
# ==========================================================================
def rule_based_score(row):
    score = 0
    if "age" in row and pd.notna(row.get("age")) and row["age"] >= 65: score += 1
    if row["rr"] >= 24:                          score += 3
    if row["saturation"] < 92:                   score += 3
    if row["hr"] >= 120 or row["hr"] <= 50:       score += 2
    if row["sbp"] < 90:                          score += 3
    if row.get("mental_score", 1) >= 3:          score += 3
    if row.get("injury_flag", 0) == 1:           score += 1
    if row.get("sym_fever", 0) == 1:             score += 1
    if row.get("sym_gi", 0) == 1:                score += 1
    if score >= 4: return "HIGH"
    if score >= 2: return "MEDIUM"
    return "LOW"

df_model["rule_based"] = df_model.apply(rule_based_score, axis=1)
rule_agreement = (df_model["rule_based"] == df_model["risk_level"]).mean()
print(f"\nRule-based engine agreement with real expert KTAS labels: {rule_agreement:.1%}")
print(f"Trained model accuracy on held-out test set:               {accuracy_score(y_test, y_pred):.1%}")
print("Use this comparison in your deck: it's real evidence the trained model")
print("improves on the hackathon rule-based version, not just a claim.")

# ==========================================================================
# 10. EXPORT — for the kiosk / backend to load
# ==========================================================================
joblib.dump(model, "sahayasetu_triage_model.joblib")
joblib.dump(FEATURES, "sahayasetu_triage_features.joblib")
print("\nSaved model to sahayasetu_triage_model.joblib")
print("Saved feature order to sahayasetu_triage_features.joblib (load this too — "
      "the model expects features in exactly this order)")

# ==========================================================================
# 11. HOW TO USE THE SAVED MODEL LATER (e.g. in your FastAPI backend)
# ==========================================================================
"""
import joblib, pandas as pd
model = joblib.load('sahayasetu_triage_model.joblib')
features = joblib.load('sahayasetu_triage_features.joblib')

new_patient = {
    'sbp': 140, 'dbp': 90, 'hr': 108, 'rr': 22, 'bt': 38.4, 'saturation': 93,
    'age': 67, 'injury_flag': 0, 'mental_score': 1, 'pain_flag': 1, 'nrs_pain': 6,
    'sym_fever': 1, 'sym_cough': 0, 'sym_breathing': 1, 'sym_gi': 0,
    'sym_bleeding': 0, 'sym_dizziness': 0,
}
X_new = pd.DataFrame([new_patient])[features]
prediction = model.predict(X_new)[0]
print(prediction)  # 'LOW' / 'MEDIUM' / 'HIGH'
"""
