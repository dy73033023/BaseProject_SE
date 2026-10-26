# 조립형 로우폴리 리소스

Blender 5.2.1 LTS에서 제작한 사람형·4족 몹·주거·자연환경 자산이다. 단위는 미터, 애니메이션은 30fps다. 게임 소스와 프로젝트 설정은 수정하지 않았다.

## 열어볼 파일

| 파일 | 내용 |
| --- | --- |
| `Blend/Assembly_Showcase.blend` | 모든 종류를 함께 배치한 조립 예시 |
| `Blend/Humans_Modular.blend` | 7등신 사람형 8개 조합, 분리된 신체·얼굴·복장·장비, 공통 18본 리그 |
| `Blend/Creatures_Modular.blend` | 낮은 위협도·공격형·중장갑 4족 3종, 교체 가능한 외골격·머리·다리·꼬리·무기팔, 27본 리그 |
| `Blend/Habitation_Kit.blend` | 주거·가구·생활 도구 32종과 4×4m 건물 조립 예시 |
| `Blend/Nature_Kit.blend` | 정글 나무·바위·고사리·통나무·포자·지면 14종 |

`Exports`에는 개별 GLB 57개가 있다. 사람형 8개와 몹 3개에는 각각 18개 애니메이션이 포함된다. 문에는 열기·닫기 2개가 있다. 사람형은 역할에 따라 같은 동작을 공유한다. 클립 인스턴스는 총 200개이며, 서로 다른 창작 동작 200개라는 뜻은 아니다.

`Previews`의 PNG는 Blender에서 직접 렌더한 자산과 주요 애니메이션 중간 포즈다. `Textures`에는 512×512 반복 재질 8세트, 총 24개 PNG가 있다. 원본 Blend는 재질 이미지를 내부에 패킹했고 GLB에도 필요한 이미지를 포함했다.

## 제작 방향

회색 보루의 임시 거주 구역과 카다쿠의 정글·폐허를 기준으로, 검은 세라마이트·낡은 은색 금속·울트라마린 청색·올리브 직물·녹슨 철·콘크리트·풍화 목재를 사용했다. 자연은 탁한 녹색, 회색 돌, 젖은 흙으로 구성했다. 스튜디오 미리보기는 형태 확인을 위해 밝게 조명했다.

사람형 기본 신체는 1.82m이며 머리 단위는 0.26m다. 갑옷과 장비는 이 공통 신체 위에 부착한다. 타이투스의 데스워치·울트라마린 조합과 경비·정찰·의무·기술·보급·피난민 조합을 제공한다.

몹은 기존 `tyranids-walk.png`의 골질 외골격·보라색 등갑·붉은 관절·긴 꼬리·낫형 앞팔을 참고했다. 보행용 네 다리와 별도의 두 무기팔로 구성했다. `Quad_Scavenger`는 작은 촉수팔과 얇은 등갑, `Quad_Stalker`는 큰 낫팔, `Quad_Siege`는 두꺼운 등갑·코뿔·등의 배기형 기관으로 구별한다. 이 세 형태와 낮은 위협도 구분은 게임용 변형이며, 공식 종의 명칭·생태를 확정하는 자료가 아니다.

## 조립과 애니메이션

- 신체 파츠를 하나의 메시로 합치지 않았다. GLB의 개별 메시 노드에도 `socket`, `part_family` 속성을 기록했다.
- 같은 리그 계열의 파츠는 같은 바인드 좌표를 사용한다. 다른 조합의 파츠를 가져와 대상 리그에 연결해 재사용한다.
- 조립 규격과 교체 방법은 `Documentation/조립_규격과_재질.md`, 전체 파츠·본 정보는 `Documentation/assembly_manifest.json`에 있다.
- 걷기↔뛰기, 회전, 공격과 이동의 합성, 점프 연결은 `Documentation/애니메이션_조합과_전환.md`와 `Documentation/animation_blending.json`을 따른다.
- Blender에서는 리그를 선택하고 Action Editor에서 `H_` 또는 `Q_` 동작을 선택한다. 모든 NLA 트랙은 기본 음소거 상태다. 한 트랙만 켜서 재생하거나 Action으로 선택한다. 문은 `Door_Open`, `Door_Close`다.
- Asset Browser의 라이브러리 폴더에 이 묶음의 `Blend` 폴더를 지정하면 신체 파츠·전체 조합·주거·자연·재질을 카탈로그별로 찾을 수 있다. 컬렉션 인스턴스 원점은 조립 기준점으로 설정했다.

## 확인 범위

57개 GLB의 구조·버퍼 범위·삼각형 인덱스·스킨 가중치·애니메이션 데이터와 Blender 원본 메시를 확인했다. 사람형·몹의 걷기·뛰기·공격·점프는 각각 5개 시점의 포즈를 렌더해 검토했다. 게임 안에서의 로딩·움직임·충돌·전투 판정은 별도 코드 작업에서 연결해야 한다. 자산에는 충돌체와 게임 로직이 들어 있지 않다.

검토 수치와 파일 해시는 `Documentation/asset_validation.json`에 있다. GLB의 메시 노드 수는 재질 분할 등에 따라 Blender 오브젝트 수와 다를 수 있다.

## 참고

- 프로젝트 내부의 전체 스토리 기획서, 마을·전장 설계, 기존 타이라니드 스프라이트.
- [Blender glTF 문서](https://docs.blender.org/manual/en/latest/addons/import_export/scene_gltf2.html): 스킨과 NLA 트랙을 애니메이션 클립으로 내보내는 방식.
- [Warhammer Studio의 타이라니드 디자인 설명](https://www.warhammer-community.com/en-gb/articles/AaqhM4th/the-hive-mind-speaks-how-the-warhammer-studio-updated-classic-tyranids/): 외형 참고. 본 묶음은 공식 배포 모델을 포함하지 않는다.
