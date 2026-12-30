#!/usr/bin/env python3
"""Neuron 벤치마크 — 공개 데이터 (scikit-learn 에 들어 있는 것) 로 Neuron 과 statsmodels · scikit-learn 을 나란히 잼

    pip install statsmodels scikit-learn
    python3 tools/nnbench.py runtime/jawbreaker [작업 폴더]

데이터 (내려받기 없음 · scikit-learn 에 들어 있음):
  diabetes       442줄 × 10열 → 1년 뒤 병의 진행 (회귀) — Efron et al. (2004) "Least Angle Regression"
  breast_cancer  569줄 × 30열 → 악성 / 양성 (분류) — Wisconsin Diagnostic Breast Cancer (UCI)

잼 것:
  1. 최소 제곱 회귀 (diabetes · 10열): 계수 · 표준오차 · p · R² · F · AIC 를 statsmodels OLS 와 (HC3 도)
  2. 2차 + 교호작용 회귀 (diabetes 에서 sex 를 뺀 9열 · 55항): 같은 비교
  3. 신경망 회귀 (diabetes): 5겹 교차 검증 R² — Neuron 과 scikit-learn MLPRegressor (숨은 층 32 · relu · 검증 20 % · 30세대 조기 멈춤 · 겹이 달라 크기만 비교)
  4. 신경망 분류 (breast_cancer): 5겹 교차 검증 정확도 — Neuron 과 MLPClassifier
결과는 표로 찍고, 1 · 2 가 어긋나면 (상대 오차 5e-6 넘음 · print 가 유효 숫자 6자리) 종료 코드 1
"""
import os
import subprocess
import sys
import tempfile

import numpy as np
import statsmodels.api as sm
from sklearn.datasets import load_breast_cancer, load_diabetes
from sklearn.model_selection import KFold, StratifiedKFold, cross_val_score
from sklearn.neural_network import MLPClassifier, MLPRegressor
from sklearn.pipeline import make_pipeline
from sklearn.preprocessing import StandardScaler


def write_csv(path, names, X, y, yname):
    with open(path, "w") as f:
        f.write(",".join(names + [yname]) + "\n")
        for row, t in zip(X, y):
            f.write(",".join("%.17g" % v for v in row) + ",%.17g\n" % t)


JB = r'''Use jawbreaker call jaw;
Use Neuron call nn;
run{
    var compound call s = [];
    var compound call cv = [];
    nn.setSeed(1);
    nn.setRegression("ols", 10, 1);
    nn.loadCsv("ols", "diabetes.csv", "%(cols)s", "y");
    nn.summary("ols") as ("s");
    print("OLS " + s);
    nn.setRobust("ols", 1);
    nn.summary("ols") as ("s");
    print("HC3 " + s);
    nn.setRegression("quad", 9, 2);
    nn.setInteraction("quad", 1);
    nn.loadCsv("quad", "diabetes.csv", "%(qcols)s", "y");
    nn.summary("quad") as ("s");
    print("QUAD " + s);
    nn.crossValidate("ols", 5, 1) as ("cv");
    print("CVOLS " + cv["r2"] + " " + cv["r2Sd"]);
    nn.setModel("mlp", [10, 32, 1], "relu", "linear");
    nn.setL2("mlp", 0.001);
    nn.setLearnRate("mlp", 0.003);
    nn.setValidation("mlp", 0.2);
    nn.setEarlyStop("mlp", 30);
    nn.loadCsv("mlp", "diabetes.csv", "%(cols)s", "y");
    nn.crossValidate("mlp", 5, 2000) as ("cv");
    print("CVMLP " + cv["r2"] + " " + cv["r2Sd"]);
    nn.setModel("cls", [30, 32, 1], "relu", "sigmoid");
    nn.setL2("cls", 0.001);
    nn.setLearnRate("cls", 0.003);
    nn.setValidation("cls", 0.2);
    nn.setEarlyStop("cls", 30);
    nn.loadCsv("cls", "cancer.csv", "%(ccols)s", "y");
    nn.crossValidate("cls", 5, 2000) as ("cv");
    print("CVCLS " + cv["accuracy"] + " " + cv["accuracySd"]);
}
'''


def parse_compound(text):
    """'[["n", 442], ["terms", ["a", "b"]], …]' (JawBreaker print) → dict"""
    import json
    return {k: v for k, v in json.loads(text)}


def rel(a, b):   # JawBreaker 의 print 는 유효 숫자 6자리 → 상대 오차 5e-6 아래면 같음
    a, b = np.asarray(a, float), np.asarray(b, float)
    return float(np.max(np.abs(a - b) / np.maximum(np.abs(b), 1e-300)))


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    jb = os.path.abspath(sys.argv[1])
    work = sys.argv[2] if len(sys.argv) > 2 else tempfile.mkdtemp(prefix="nnbench-")
    os.makedirs(work, exist_ok=True)
    d = load_diabetes()
    dn = [n.replace(" ", "_") for n in d.feature_names]
    write_csv(os.path.join(work, "diabetes.csv"), dn, d.data, d.target, "y")
    c = load_breast_cancer()
    cn = ["c%d" % (i + 1) for i in range(c.data.shape[1])]
    write_csv(os.path.join(work, "cancer.csv"), cn, c.data, c.target, "y")
    with open(os.path.join(work, "project.jbs"), "w") as f:
        f.write("jbs 1\nname = nnbench\nmain = main.jb\n")
    with open(os.path.join(work, "main.jb"), "w") as f:
        f.write(JB % {"cols": ",".join(dn), "qcols": ",".join(n for n in dn if n != "sex"), "ccols": ",".join(cn)})
    out = subprocess.run([jb, "--no-box", "--mute", work], capture_output=True, text=True, timeout=1800)
    lines = {}
    for ln in out.stdout.splitlines():
        k, _, v = ln.partition(" ")
        lines[k] = v
    if "CVCLS" not in lines:
        print(out.stdout, out.stderr)
        return 1
    bad = 0

    def cmp_ols(tag, X, robust):
        nonlocal bad
        r = sm.OLS(d.target, X).fit(cov_type="HC3", use_t=True) if robust else sm.OLS(d.target, X).fit()
        s = parse_compound(lines[tag])
        rows = [("coef", s["coef"], r.params), ("se", s["se"], r.bse), ("p", s["p"], r.pvalues),
                ("r2", [s["r2"]], [r.rsquared]), ("adjR2", [s["adjR2"]], [r.rsquared_adj]), ("F", [s["F"]], [r.fvalue]),
                ("aic", [s["aic"]], [r.aic]), ("bic", [s["bic"]], [r.bic])]
        print("\n== %s (n = %d · 항 %d)" % (tag, s["n"], s["nTerms"]))
        print("  %-6s %14s" % ("값", "최대 상대 오차"))
        for nm, a, b in rows:
            e = rel(a, b)
            flag = "" if e < 5e-6 else "  ← 어긋남"
            bad += e >= 5e-6
            print("  %-6s %14.2e%s" % (nm, e, flag))

    X1 = sm.add_constant(d.data)
    cmp_ols("OLS", X1, False)
    cmp_ols("HC3", X1, True)
    q = [i for i, n in enumerate(dn) if n != "sex"]   # sex 는 두 값뿐이라 sex² 이 절편 · sex 와 겹침 (Neuron 도 공선성 오류)
    cols = [np.ones(len(d.target))] + [d.data[:, i] for i in q] + [d.data[:, i] ** 2 for i in q]
    cols += [d.data[:, q[a]] * d.data[:, q[b]] for a in range(len(q)) for b in range(a + 1, len(q))]
    cmp_ols("QUAD", np.column_stack(cols), False)

    kf = KFold(5, shuffle=True, random_state=0)
    from sklearn.linear_model import LinearRegression
    lr = cross_val_score(LinearRegression(), d.data, d.target, cv=kf, scoring="r2")
    es = dict(alpha=1e-3, learning_rate_init=3e-3, max_iter=2000, early_stopping=True, validation_fraction=0.2, n_iter_no_change=30, random_state=0)   # 두 쪽 다: 검증 20 % · 30세대 조기 멈춤
    mlp = cross_val_score(make_pipeline(StandardScaler(), MLPRegressor(hidden_layer_sizes=(32,), **es)),
                          d.data, d.target, cv=kf, scoring="r2")
    cls = cross_val_score(make_pipeline(StandardScaler(), MLPClassifier(hidden_layer_sizes=(32,), **es)),
                          c.data, c.target, cv=StratifiedKFold(5, shuffle=True, random_state=0), scoring="accuracy")
    print("\n== 5겹 교차 검증 (겹 나누기가 서로 달라 크기만 비교)")
    print("  %-28s %18s %18s" % ("", "Neuron", "scikit-learn"))
    for nm, key, sk in [("최소 제곱 R² (diabetes)", "CVOLS", lr), ("신경망 R² (diabetes)", "CVMLP", mlp), ("신경망 정확도 (breast_cancer)", "CVCLS", cls)]:
        m, sd = (float(v) for v in lines[key].split())
        print("  %-28s %9.4f ± %.4f %9.4f ± %.4f" % (nm, m, sd, sk.mean(), sk.std(ddof=1)))
    print("\n%s" % ("어긋난 값 없음" if not bad else "어긋난 값 %d개" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
