# Actor와 SceneGraph 구조

화면에 배치되는 플레이어, 적, 발사체, 아이템, 건물, 장식, 범위 표시와 HUD를 Actor로 관리합니다. 하나의 건물에 속한 창문이나 아이템을 구성하는 박스 등은 해당 Actor의 하위 메시입니다.

## 역할

| 파일 | 담당 내용 |
| --- | --- |
| SimpleGame/Actor.h, Actor.cpp | 공통 식별자, 부모 기준 위치, 월드 위치, 활성화·표시 상태, 갱신·그리기 인터페이스 |
| SimpleGame/SceneGraph.h, SceneGraph.cpp | Actor 소유권, 생성·삭제·부모 변경, 검색, 단계별 갱신과 계층 렌더링 |
| SimpleGame/PlayerActor.h, PlayerActor.cpp | 플레이어 이동·표시, 자동 무기, 동행 드론, 범위 표시 |
| SimpleGame/EnemyActor.h, EnemyActor.cpp | 적 이동·피격·공격·표시 |
| SimpleGame/ProjectileActor.h, ProjectileActor.cpp | 발사체 이동·충돌·표시 |
| SimpleGame/PickupActor.h, PickupActor.cpp | 아이템 흡인·수집·표시 |
| SimpleGame/EnvironmentActors.h, EnvironmentActors.cpp | 정적 메시 그룹, 건물, 지면, 가로등과 동적 장식 |
| SimpleGame/HudActor.h, HudActor.cpp | 한글 HUD. 후처리 합성 뒤 Overlay 단계에서 표시 |
| SimpleGame/PlayerStats.h, PlayerStats.cpp | 경험치, 성장, 체력, 공격력, 사거리, 자석 지속 시간 |
| SimpleGame/NavigationField.h, NavigationField.cpp | 공유 경로 거리장과 도달 가능한 적 생성 위치 |
| SimpleGame/GameEvents.h | 처치·수집·피격·성장 결과 전달 |
| SimpleGame/LevelOne.h, LevelOne.cpp | 훈련 목표, 적 생성 주기, 처치 보상, 진행 안내 |
| SimpleGame/PrototypeWorld.h, PrototypeWorld.cpp | 씬 구성, 청크 스트리밍, 충돌 공간 인덱스, 카메라와 전체 진행 연결 |

## 기본 계층

```text
SceneGraph
├─ TerrainRoot
│  └─ Chunk (청크 좌표에 배치)
│     ├─ CachedGroupActor
│     │  ├─ GeometryActor (지면·도로·광장 기반)
│     │  ├─ BuildingActor ...
│     │  └─ GeometryActor (가로등) ...
│     ├─ DecorationActor (배달 드론)
│     ├─ DecorationActor (광장 조명, 해당 청크에만)
│     └─ DecorationActor (청크 경계)
├─ PlayerActor
│  ├─ AutoWeaponActor
│  ├─ CompanionDroneActor
│  └─ RangeIndicatorActor
├─ CombatRoot
│  ├─ EnemyActor ...
│  ├─ ProjectileActor ...
│  └─ PickupActor ...
└─ HudActor
```

청크 루트를 삭제하면 해당 계층 전체를 함께 제거합니다. 전투 Actor는 별도 루트에 두고 각자의 수명·거리 규칙으로 정리합니다. 현재 Transform은 **위치 이동만 지원**하며 부모의 회전·크기 상속은 아직 구현하지 않았습니다. 월드 오브젝트는 XYZ 위치를 상속하고, HUD는 XY를 화면 픽셀 오프셋으로 사용합니다. 충돌은 지면 XY 기준입니다.

## 생성과 제어

```cpp
#include "PickupActor.h"

SceneGraph& scene = world.Scene();
const ActorId parent = world.CombatRoot();
const Point local = scene.ToLocal(parent, {122, 32, 0});
auto& item = scene.Spawn<PickupActor>(parent, local, DropType::Soul);
const ActorId itemId = item.Id();
scene.Commit();

if (auto actor = scene.Find<PickupActor>(itemId))
{
    actor->SetWorldPosition({150, 32, 0});
}

scene.Reparent(itemId, 0, true); // 0은 루트. 현재 월드 위치 유지.
scene.Commit();
scene.Destroy(itemId);
scene.Commit();
```

- 생성자는 부모 기준 위치를 받습니다. 생성 직후 반환된 참조로 초기화할 수 있지만, 연결 전에는 Find와 Query에 노출되지 않습니다. 부모는 자식보다 먼저 생성해야 합니다.
- Spawn은 소유권을 SceneGraph에 넘깁니다. 별도로 delete하지 않습니다. 장기간 참조는 포인터 대신 ActorId를 보관하고 Find로 조회합니다. Clear 후에도 식별자를 재사용하지 않습니다.
- Destroy는 즉시 비활성 상태로 표시하고 안전한 정리 시점에 메모리를 해제합니다. 부모 삭제는 자식에도 적용됩니다.
- Reparent는 연결된 노드에 대해 요청을 큐에 넣고 Commit에서 적용합니다. 순환 관계를 거부합니다. 반환값은 요청 접수 여부이며, 적용 전에 대상 부모가 삭제되면 요청은 적용되지 않습니다.
- SetVisible(false)는 계층의 표시만 중단합니다. SetEnabled(false)는 자식의 갱신·표시와 활성 검색도 중단합니다.
- Query<T>()는 활성화된 해당 타입의 Actor를 조회합니다.

## 갱신과 이벤트

플레이어 → 장식 → 적 → 무기 → 발사체 → 아이템 순서로 갱신합니다. 각 단계가 끝날 때 생성·삭제·부모 변경을 반영합니다. 무기 단계에서 생성한 발사체는 같은 프레임의 발사체 단계부터 동작합니다. 갱신 도중 Commit을 직접 호출해도 현재 순회를 깨뜨리지 않습니다.

Actor 갱신 뒤 LevelOne이 결과 이벤트를 소비하여 처치 보상·안내·목표와 적 생성 주기를 처리합니다. 이때 생성한 보상과 적은 그 프레임에 표시되고 다음 프레임부터 갱신됩니다. 체력 소진 시 뒤쪽 전투 단계를 멈추고 R 재시작으로 씬을 새로 구성합니다.

건물의 현재 월드 위치를 기준으로 Actor 갱신 전에 충돌 경계를 수집합니다. 목록이나 경계가 바뀐 경우에만 공간 인덱스를 다시 구성하며, 충돌 검사는 해당 업데이트의 경계 스냅샷을 사용합니다. 갱신 도중 건물을 움직이거나 부모를 바꾸면 충돌 위치는 다음 프레임에 반영됩니다. 현재 건물은 정적입니다. 움직이는 장애물을 추가할 때에는 이동 이후 충돌 인덱스 갱신 순서와 경로장 갱신 정책을 함께 확장해야 합니다.

## 메시 캐시와 확장

CachedGroupActor는 정적 자식의 로컬 형상을 청크 단위로 CPU 캐시에 보관하도록 요청합니다. Renderer는 활성 청크를 두 종류의 통합 GPU 배치로 구성합니다. 자식의 위치·표시·활성 상태·형상이나 계층이 바뀌면 변경 번호가 상위로 전달되어 캐시를 새로 만듭니다. 부모 전체의 위치만 바뀌는 경우에는 청크 로컬 형상을 재사용하되 통합 배치의 위치를 다시 구성합니다. 동적 드론과 광장 조명은 캐시 그룹 밖에 배치합니다.

캐시 키는 월드 시드·청크 X·청크 Y·변경 번호입니다. 다른 캐시 그룹을 추가할 때에는 그룹마다 충돌하지 않는 키를 부여해야 합니다. 캐시 그룹 중첩과 동적 Actor의 캐시 그룹 내부 배치는 현재 지원 대상으로 삼지 않습니다. 파생 Actor가 자체 정적 형상을 수정하면 MarkChanged()를 호출해야 합니다.

새 오브젝트는 Actor를 상속하고 OnUpdate/OnDraw를 구현한 뒤 SceneGraph::Spawn으로 배치합니다. 수치 성장과 경로 탐색은 분리된 클래스를 사용하므로 새 레벨에서 재사용할 수 있습니다. ActorContext는 현재 PrototypeWorld 서비스를 사용하므로 월드 구현까지 독립적인 범용 엔진 인터페이스는 후속 확장 대상입니다.

동적 Actor는 DrawModel을 통해 반복 형상을 파일·메모리 캐시에서 재사용합니다. 상세한 성능 구조와 로그는 `렌더링_성능개선_보고서.md`를 참고하세요.

## 확인 범위

프로젝트 소스 등록, 기존 호출 연결과 소유권·수명 처리를 소스 수준에서 검토했습니다. 사용자 요청에 따라 빌드·실행·화면 확인은 수행하지 않았습니다. 기존 파밍 항목과 함께 청크 이동, R 재시작, Q/C 표시 전환, 일시정지와 후처리를 직접 확인할 수 있습니다.
