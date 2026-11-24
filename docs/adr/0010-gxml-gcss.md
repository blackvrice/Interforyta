# ADR 0010 — GXML·GCSS 작성 표준과 컴파일러 실험

상태 **공식 개발 방향 · 제품 문법·ABI 채택 대기**. 결정일 **2026-11-24**.

기존 ADR 0001의 선언형 경로를 **GXML과 GCSS**로 구체화한다. C++ Builder는 코드 기반 작성 경로로 유지하고, C++은 비즈니스 로직·등록된 명령과 호스트 상태를 소유한다. 두 작성 경로, Compiler·Designer·LSP는 버전이 있는 공통 문서와 의미 레지스트리를 공유하도록 설계한다. 기존 대안과 사례는 회귀 기준으로 보존한다. P3-01~09의 완료 범위와 P3-08 승인 대기는 기존 항목에 유지한다. [GXML 스키마](../GXML_SPEC.md) · [GCSS 규격](../GCSS_SPEC.md)

초기 구현은 검증된 Expat XML 파서와 제한 GCSS 규칙을 쓰고, 기존 DSL의 검사기와 생성된 C++ 실행 경로를 재사용한다. GXML·GCSS의 제품 스키마, 파일·바이너리 호환성 및 배포 형식은 후속 수용 대상이다. Binary UI·Bytecode·Hybrid를 동일 부하에서 대조한 뒤 배포 기본 후보를 선정한다. 이전 초안의 typed C++ AOT는 첫 실행 가능한 비교 경로다. [컴파일러와 비교 설계](../GXML_COMPILER.md)

크기·색과 등록 명령을 한 화면에서 대조했고 기존 C++·XML과 DSL/AOT 회귀를 실행했다. 이후 비교는 통합 렌더·대형 동적 상태·독립 작성자·도구가 필요한 범위를 포함한다. **G2 CONDITIONAL · G3 BLOCKED**다. [P3 프로토타입 증거](../research/GXML_PHASE3_REPORT.md)
