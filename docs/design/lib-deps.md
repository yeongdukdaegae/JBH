# 내장 라이브러리 종속 관계 (0.10.1)

> 원본: `editor/native/docs/ko/*.jbl` 머리말의 "같은 파일에 Use ○○ 가 있어야 함" 규칙.
![종속 관계](lib-deps.png)

> 실선 = 종속 (부모를 같은 파일에 Use 해야 함) · 점선 = 함께 쓰는 관계 (종속은 아님)

```mermaid
flowchart TD
    classDef root fill:#2b6cb0,color:#fff,stroke:#1a4971
    classDef free fill:#4a5568,color:#fff,stroke:#2d3748
    classDef both fill:#805ad5,color:#fff,stroke:#553c9a
    classDef d2 fill:#38a169,color:#fff,stroke:#276749
    classDef d3 fill:#dd6b20,color:#fff,stroke:#9c4221

    subgraph FREE["독립 (부모 없음)"]
        jawbreaker:::free
        Zerver:::free
        Store:::free
        Locmitt:::free
        PageJaw:::free
        GLManager:::free
    end

    DisPlayer["DisPlayer (2D)"]:::root
    obJector["obJector (3D)"]:::root

    DisPlayer --> colliders:::d2
    DisPlayer --> Canvas:::both
    DisPlayer --> Magellan:::both
    DisPlayer --> wakppuBall:::both
    DisPlayer --> SteamFunk:::both

    obJector --> Canvas
    obJector --> Magellan
    obJector --> wakppuBall
    obJector --> SteamFunk
    obJector --> YunMint:::d3
    obJector --> jook:::d3
    obJector --> Fluwery:::d3
    obJector --> Terra:::d3
    obJector --> optix:::d3

    Canvas --> SeongBin:::d2
    Magellan --> soundMaster:::both
    wakppuBall --> KefRame:::both

    Fluwery -.->|몸끼리 밂| jook
    Terra -.->|지형 충돌| jook
    GLManager -.->|GPU 로 그림| obJector
    SeongBin -.-|2D 카메라 · 3D 는| YunMint
```

## 색

| 색 | 뜻 |
|---|---|
| 파랑 | 화면 뿌리 (DisPlayer · obJector) |
| 회색 | 독립 |
| 보라 | 2D · 3D 둘 다 |
| 초록 | 2D 전용 |
| 주황 | 3D 전용 |

## 수치

| 항목 | 값 |
|---|---|
| 전체 | 21 |
| 독립 | 8 (뿌리 2 포함) |
| 종속 | 13 |
| 가장 깊은 단계 | 3 (DisPlayer → Canvas → SeongBin · DisPlayer → Magellan → soundMaster · obJector → wakppuBall → KefRame) |
| 자식이 가장 많은 것 | obJector 9 · DisPlayer 5 |
