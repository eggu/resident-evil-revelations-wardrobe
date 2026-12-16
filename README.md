# RERev Wardrobe

Resident Evil Revelations(PC Steam)에서 게임 파일을 덮어쓰지 않고, 게임 안 설정 창에서 캐릭터별 의상과 의상 모드를 바꿉니다. 원래 의상의 부위별 색 바꾸기와 텍스처 다시 칠하기도 지원합니다.

[English](README.en.md)

## 필요한 것

- Resident Evil Revelations Steam PC판(현재 Steam 버전)
- 게임 폴더의 32비트 ASI 로더. FusionFix를 쓰고 있다면 이미 있습니다. 없다면 [ASI 로더 설치](#asi-로더-설치)를 보세요.

## ASI 로더 설치

게임 폴더(`rerev.exe`가 있는 폴더)에 `winmm.dll`이 이미 있다면 건너뛰세요.

1. Ultimate ASI Loader 배포 페이지를 엽니다: https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases
2. 최신 릴리스에서 **`Ultimate-ASI-Loader.zip`**(32비트용, `_x64`가 붙지 않은 파일)을 내려받습니다.
3. 압축 파일 안의 `dinput8.dll`을 게임 폴더에 복사하고 이름을 **`winmm.dll`**로 바꿉니다.

## 설치

1. 게임을 종료합니다.
2. Steam 라이브러리에서 Resident Evil Revelations를 오른쪽 클릭하고 **관리 → 로컬 파일 보기**를 눌러 게임 폴더를 엽니다.
3. 압축 파일 안의 `scripts` 폴더와 `Wardrobe` 폴더를 게임 폴더에 풀어 넣습니다. 폴더를 합칠지 물으면 **예**를 고릅니다. `scripts` 폴더에 `RERev.Wardrobe.asi`가 들어가야 합니다.
4. 게임을 실행합니다.

## 사용법

게임에서 **F9**를 누르면 설정 창이 열리고 F9로 닫힙니다. 다른 키를 쓰려면 `scripts\RERev.Wardrobe.ini`의 `[Keys]`에서 `PanelKey`를 바꾸고(`F1`–`F24` 또는 글자·숫자 한 개) 게임을 다시 시작합니다.

**Wardrobe 탭**

- 캐릭터와 의상을 고른 뒤 **Mod** 목록에서 변형을 고릅니다. `original`은 게임 원래 의상이고, 나머지는 직접 넣은 모드입니다. `(shuffle)`은 게임이 그 의상을 불러올 때마다 `original`과 모드 중 하나를 무작위로 고릅니다(모드가 하나 이상 있을 때). 목록에서 체크를 해제한 변형은 shuffle에서 빠집니다.
- 캐릭터 선택 화면의 모델에는 바로 반영됩니다. 게임 플레이 중에는 게임이 그 의상을 다시 불러올 때(다음 스테이지나 다음 장면을 불러올 때) 바뀝니다.
- **Parts**: 원래 의상(`original`)의 부위별(옷, 장비, 머리카락 등) 색과 불투명도를 바꿉니다. `original`을 고른 상태에서는 **skin**을 펼쳐 노출된 피부색도 조절할 수 있습니다. 이름을 오른쪽 클릭하면 초기화됩니다.
- **Repaint**: 현재 의상의 텍스처를 흰색을 포함한 원하는 색으로 칠합니다. **tint** 모드는 대신 텍스처 색에 색을 곱합니다. 원래 의상에서 Parts가 맡은 텍스처는 Repaint로 칠하지 않습니다.

Parts와 Repaint는 바로 보입니다. 선택한 내용은 `scripts\RERev.Wardrobe.ini`에 저장됩니다.

**Settings 탭**: 설정 창 키, 버전과 로그 파일, 캐시를 다룹니다. Wardrobe가 만든 아카이브는 `Wardrobe\_cache`에 보관되며, 폴더가 한도(`[Cache]`의 `LimitMB`, 기본 4096 MB, 0이면 제한 없음)를 넘으면 가장 오래 쓰지 않은 파일부터 삭제됩니다. **Clear cache**는 게임이 지금 쓰지 않는 파일을 모두 삭제하며, 필요하면 다시 만들어집니다.

### 질 Diver 모드를 Beach에서 입기

질 Diver(1010)용 의상 모드를 Beach(1110)의 Mod 목록에서도 `모드 이름 (1010)`으로 고를 수 있습니다. 두 의상의 뼈대가 맞는 모드만 나옵니다.

## 의상 모드 추가

의상 모드는 게임 파일을 덮어쓰지 않고 Wardrobe 폴더에 넣습니다. 그래서 설정 창에서 모드마다 켜고 끌 수 있습니다.

1. 의상 모드를 내려받아 7-Zip이나 Windows로 **압축을 풉니다**(오른쪽 클릭 → 압축 풀기). `.zip`, `.7z`, `.rar` 상태로는 읽지 못합니다.
2. 풀린 폴더를 그대로 게임 폴더의 `Wardrobe\_mods`에 옮깁니다(폴더가 없으면 만듭니다). 예: `Wardrobe\_mods\My Costume Mod\…`. 모드 설명에 `nativePC`에 복사하라고 되어 있어도 안의 파일 배치를 바꾸거나 게임 폴더에 복사하지 마세요.
3. 게임을 실행하고 **F9**를 누른 뒤, 모드가 바꾸는 캐릭터와 의상을 고르고 **Mod** 목록에서 모드를 선택합니다. 폴더 이름으로 표시되고, 선택지가 여럿인 모드는 선택지마다 따로 나옵니다. 모드에 캐릭터 선택 화면용 파일이 있으면 함께 쓰입니다.

모드가 목록에 나오지 않으면:

- 압축을 풀지 않았거나, 모드 폴더가 `Wardrobe\_mods` 바로 아래에 있지 않습니다.
- 의상 모드가 아닙니다(DLL/ASI 도구, 게임 전체 사운드·텍스처 팩). 그 모드의 설명대로 설치하세요.
- 여러 의상(9벌 이상)을 한꺼번에 바꾸는 게임 전체 팩은 추가하지 않습니다.
- 게임을 켠 뒤 모드 폴더 안의 파일을 바꿨다면 게임을 다시 시작하세요.

또는 모드의 `.arc` 파일을 직접 만든 폴더에 넣습니다.

```
Wardrobe\<캐릭터>\<의상 번호>\<모드 이름>\pl<의상 번호>.arc
```

예: `Wardrobe\jill\1010\My Mod\pl1010.arc`. `.arc` 파일 이름은 모드에 들어 있는 그대로 두고, 모드 폴더 이름이 설정 창에 표시됩니다. 캐릭터와 의상 폴더 이름:

| 캐릭터 | 의상 번호 |
|---|---|
| `chris` | `1000`, `1100`, `1200`, `1300`, `1400` |
| `jill` | `1010`, `1110`, `1210`, `1310` |
| `parker` | `1020`, `1120`, `1220`, `1420` |
| `jessica` | `1030`, `1130`, `1230`, `1330` |
| `keith` | `1040`, `1140`, `1240` |
| `quint` | `1050`, `1150`, `1250` |
| `obrian` | `1060` |
| `raymond` | `1070` |
| `morgan` | `1080` |
| `norman` | `1090` |
| `rachael` | `10a0` |
| `hunk` | `10b0` |

`_parts` 폴더는 Parts 데이터이니 지우지 마세요.

## 알려진 제한 사항

- Parts는 게임 원래 의상에서만 쓸 수 있습니다. 의상 모드는 부위가 나뉘어 있지 않아서, Repaint로 칠하면 고른 텍스처 전체가 한 색으로 칠해집니다.
- 설정 창은 영어로만 표시됩니다.
- 게임 실행 파일이 예상과 다르면 선택 화면 즉시 반영과 의상 다시 불러오기가 꺼지고, 바꾼 의상은 게임이 그 의상을 다음에 불러올 때 보입니다.

## 제거

게임을 종료하고 `scripts` 폴더의 `RERev.Wardrobe.asi`, `RERev.Wardrobe.ini`, `RERev.Wardrobe.log`, `RERev.Wardrobe.log.prev`를 삭제합니다. 모드를 남겨 둘 필요가 없다면 게임 폴더의 `Wardrobe` 폴더도 삭제합니다. 게임 원래 파일은 바뀌지 않습니다.

## 문제 제보

제보는 이 모드의 Nexus Mods 페이지 **Bugs** 탭으로 받습니다.

1. 문제가 생길 때까지 플레이한 뒤 게임을 종료합니다.
2. 게임을 다시 켜기 전에 `scripts` 폴더의 다음 파일을 ZIP 하나로 묶어 Google Drive 같은 곳에 올리고, 공유 링크를 제보에 적습니다(로그는 게임을 켤 때마다 새로 쓰입니다).
   - `RERev.Wardrobe.log`
   - `RERev.Wardrobe.ini`
3. 무엇을 봤는지, 고른 캐릭터·의상·모드, 함께 쓰는 다른 모드를 적어 주세요. 가능하면 스크린샷도 함께 올려 주세요.

파일에는 게임과 모드 데이터(설정, 동작 기록, 파일 경로)만 있습니다.

## 빌드

macOS 또는 Linux에서 Python 3, 호스트 C++ 컴파일러, MinGW-w64의 i686 컴파일러(`i686-w64-mingw32-gcc`, `i686-w64-mingw32-g++`)가 필요합니다. `vendor` 폴더에 Dear ImGui와 MinHook이 들어 있습니다.

```sh
python3 build.py
```

호스트 테스트를 실행한 뒤 `dist/RERev.Wardrobe.asi`를 만듭니다. Parts 데이터는 게임 아카이브에서 만듭니다.

```sh
uv run --with pillow --with numpy python tools/rerev_parts.py "<게임 폴더>/nativePC/archive/game/chara/pl" <출력 폴더>
```

라이선스는 `LICENSE`와 `THIRD_PARTY_LICENSES.txt`를 참고하세요.
