cmake_minimum_required(VERSION 3.24)
project(AnimationLimitExtender VERSION 0.10.28 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_SE OFF CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
include(FetchContent)
FetchContent_Declare(commonlibsse
  GIT_REPOSITORY https://github.com/CharmedBaryon/CommonLibSSE-NG.git
  GIT_TAG v3.7.0
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(commonlibsse)
include(${commonlibsse_SOURCE_DIR}/cmake/CommonLibSSE.cmake)
add_commonlibsse_plugin(AnimationLimitExtender SOURCES src/plugin.cpp)

# CommonLib headers require the shared definitions before Relocation.h.
# Apply to every translation unit, including generated plugin metadata.
target_precompile_headers(AnimationLimitExtender PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/PCH.h")

# Standalone registry tests; no engine dependencies.
add_executable(ALERegistryTests tests/VirtualRegistryTests.cpp)
target_include_directories(ALERegistryTests PRIVATE src)
enable_testing()
add_test(NAME ALERegistryTests COMMAND ALERegistryTests)

add_executable(ALESlotResolverTests tests/SlotResolverTests.cpp)
target_include_directories(ALESlotResolverTests PRIVATE src)
add_test(NAME ALESlotResolverTests COMMAND ALESlotResolverTests)

add_executable(ALEBindingPoolTests tests/BindingPoolTests.cpp)
target_include_directories(ALEBindingPoolTests PRIVATE src)
add_test(NAME ALEBindingPoolTests COMMAND ALEBindingPoolTests)

add_executable(ALEReleaseEvidenceTests tests/ReleaseEvidenceTests.cpp)
target_include_directories(ALEReleaseEvidenceTests PRIVATE src)
add_test(NAME ALEReleaseEvidenceTests COMMAND ALEReleaseEvidenceTests)

add_executable(ALEPendingRequestsTests tests/PendingRequestsTests.cpp)
target_include_directories(ALEPendingRequestsTests PRIVATE src)
add_test(NAME ALEPendingRequestsTests COMMAND ALEPendingRequestsTests)

add_executable(ALEExtendedIndexTests tests/ExtendedIndexTests.cpp)
target_include_directories(ALEExtendedIndexTests PRIVATE src)
add_test(NAME ALEExtendedIndexTests COMMAND ALEExtendedIndexTests)

add_executable(ALEClipSidecarTests tests/ClipSidecarTests.cpp)
target_include_directories(ALEClipSidecarTests PRIVATE src)
add_test(NAME ALEClipSidecarTests COMMAND ALEClipSidecarTests)

add_executable(ALEPackfileViewTests tests/PackfileViewTests.cpp)
target_include_directories(ALEPackfileViewTests PRIVATE src)
add_test(NAME ALEPackfileViewTests COMMAND ALEPackfileViewTests)

add_executable(ALESplineValidationTests tests/SplineValidationTests.cpp)
target_include_directories(ALESplineValidationTests PRIVATE src)
add_test(NAME ALESplineValidationTests COMMAND ALESplineValidationTests)

add_executable(ALEIndependentRegistryTests tests/IndependentRegistryTests.cpp)
target_include_directories(ALEIndependentRegistryTests PRIVATE src)
add_test(NAME ALEIndependentRegistryTests COMMAND ALEIndependentRegistryTests)

add_executable(ALEAdditionalIdsTests tests/AdditionalIdsTests.cpp)
target_include_directories(ALEAdditionalIdsTests PRIVATE src)
add_test(NAME ALEAdditionalIdsTests COMMAND ALEAdditionalIdsTests)

add_executable(ALERejectionRegistryTests tests/RejectionRegistryTests.cpp)
target_include_directories(ALERejectionRegistryTests PRIVATE src)
add_test(NAME ALERejectionRegistryTests COMMAND ALERejectionRegistryTests)

add_executable(ALERejectionSnapshotsTests tests/RejectionSnapshotsTests.cpp)
target_include_directories(ALERejectionSnapshotsTests PRIVATE src)
add_test(NAME ALERejectionSnapshotsTests COMMAND ALERejectionSnapshotsTests)

add_executable(ALEReplacementIdentityTests tests/ReplacementIdentityTests.cpp)
target_include_directories(ALEReplacementIdentityTests PRIVATE src)
add_test(NAME ALEReplacementIdentityTests COMMAND ALEReplacementIdentityTests)

add_executable(ALESelectionTests tests/ALESelectionTests.cpp)
target_include_directories(ALESelectionTests PRIVATE integrations/oar)
add_test(NAME ALESelectionTests COMMAND ALESelectionTests)

add_executable(ALECatalogBindingTests tests/CatalogBindingTests.cpp)
target_include_directories(ALECatalogBindingTests PRIVATE src)
add_test(NAME ALECatalogBindingTests COMMAND ALECatalogBindingTests)

add_executable(ALEScalarSplineTests tests/ScalarSplineTests.cpp)
target_include_directories(ALEScalarSplineTests PRIVATE src)
add_test(NAME ALEScalarSplineTests COMMAND ALEScalarSplineTests)

add_executable(ALEDecodedPoseTests tests/DecodedPoseTests.cpp)
target_include_directories(ALEDecodedPoseTests PRIVATE src)
add_test(NAME ALEDecodedPoseTests COMMAND ALEDecodedPoseTests)

add_executable(ALEUniformCurveTests tests/UniformCurveTests.cpp)
target_include_directories(ALEUniformCurveTests PRIVATE src)
add_test(NAME ALEUniformCurveTests COMMAND ALEUniformCurveTests)

add_executable(ALEHkxInspect tools/HkxInspect.cpp)
target_include_directories(ALEHkxInspect PRIVATE src)

add_executable(ALEAnimationClassSummaryTests tests/AnimationClassSummaryTests.cpp)
target_include_directories(ALEAnimationClassSummaryTests PRIVATE src)
add_test(NAME ALEAnimationClassSummaryTests COMMAND ALEAnimationClassSummaryTests)

add_executable(ALEInterleavedPoseTests tests/InterleavedPoseTests.cpp)
target_include_directories(ALEInterleavedPoseTests PRIVATE src)
add_test(NAME ALEInterleavedPoseTests COMMAND ALEInterleavedPoseTests)

add_executable(ALEInterleavedReadTests tests/InterleavedReadTests.cpp)
target_include_directories(ALEInterleavedReadTests PRIVATE src)
add_test(NAME ALEInterleavedReadTests COMMAND ALEInterleavedReadTests)

add_executable(ALEPoseMappingTests tests/PoseMappingTests.cpp)
target_include_directories(ALEPoseMappingTests PRIVATE src)
add_test(NAME ALEPoseMappingTests COMMAND ALEPoseMappingTests)

add_executable(ALESkeletonPoseTests tests/SkeletonPoseTests.cpp)
target_include_directories(ALESkeletonPoseTests PRIVATE src)
add_test(NAME ALESkeletonPoseTests COMMAND ALESkeletonPoseTests)

add_executable(ALEAnimationTimelineTests tests/AnimationTimelineTests.cpp)
target_include_directories(ALEAnimationTimelineTests PRIVATE src)
add_test(NAME ALEAnimationTimelineTests COMMAND ALEAnimationTimelineTests)

add_executable(ALEReferenceMotionTests tests/ReferenceMotionTests.cpp)
target_include_directories(ALEReferenceMotionTests PRIVATE src)
add_test(NAME ALEReferenceMotionTests COMMAND ALEReferenceMotionTests)

add_executable(ALEReferenceFrameTrackTests tests/ReferenceFrameTrackTests.cpp)
target_include_directories(ALEReferenceFrameTrackTests PRIVATE src)
add_test(NAME ALEReferenceFrameTrackTests COMMAND ALEReferenceFrameTrackTests)
