# run 제어와 코어

run 에 이름을 붙이면 다른 run 에서 그 run 을 멈추거나 얼렸다가 되살릴 수 있습니다. run 을 특정 CPU 코어에 묶을 수도 있습니다.

## 이름 붙이기

```jb
run call physics{
    loop{ /* 물리 계산 */ wait(10); }
}

run{
    wait(3000);
    freezeRun("physics");     // 그 자리에서 얼림 (wait 남은 시간도 멈춤)
    wait(1000);
    reviveRun("physics");     // 얼린 자리부터 이어서
}
```

| 명령 | 동작 |
|---|---|
| `breakRun("id")` | 그 run 을 멈춤 (다음 문장에서 끝 · 다시 돌지 않음) |
| `freezeRun("id")` | 그 자리에서 얼림 |
| `reviveRun("id")` | 얼린 run 을 되살림 |
| `runState("id")` | 0 돎 · 1 얼림 · 2 끝남 |
| `runId()` | 지금 run 의 id |

- 이름이 없는 run 도 파일 경로와 순서로 만든 고정 id 가 있습니다 (`runId()` 로 확인).
- 자기 자신을 얼리면 다른 run 이 되살려야 합니다.

## 코어 지정

| 꼴 | 뜻 |
|---|---|
| `run{ }` | 운영체제가 자동으로 배정 (기본 · 보통 가장 빠름) |
| `run setCore(n){ }` | n 번 코어 (0 부터) 에 묶음 |
| `run setMultiCore([a, b, …]){ }` | 고른 코어들 중에서만 실행 · `-1` 이 있으면 자동 |
| `run call 이름 setCore(n){ }` | 이름과 코어를 함께 |

- PC 에 없는 코어 번호는 로그를 남기고 자동 배정합니다.
- HTML · Lite 에서는 코어를 묶지 않고 그냥 run 으로 동작합니다.

## 엔진 코어 수와 몫 나누기

맨 위 단계 (Use 와 run 사이) 에 씁니다.

| 명령 | 뜻 |
|---|---|
| `jaw.setMaxCore(n);` | 엔진이 나눠 쓰는 최대 코어 수 (지형 굽기 · 물 계산 등) · 0 = 자동 · PC 보다 크면 PC 코어 수 |
| `jaw.setCoreShare([70, 20, 10]);` | 코어 하나를 가상 코어 0, 1, 2 … 의 몫으로 나눔 |
| `run setVirtualCore(k){ }` | 그 run 을 가상 코어 k 에 등록 — 몫만큼 차례를 받음 |
| `jaw.maxCore` | 지금 쓰는 코어 수 |

특별한 이유가 없으면 코어를 지정하지 마십시오. 운영체제의 자동 배정이 보통 가장 빠릅니다.
