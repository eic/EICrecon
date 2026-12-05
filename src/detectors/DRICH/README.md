# dRICH

## Algorithms and Data Flowchart

The following is a flowchart of algorithms and collections corresponding to the digitization
of the **D**ual **R**ing **I**maging **Ch**erenkov (dRICH) detector. Particle identification
with Indirect Ray Tracing (IRT) is provided by the `RICH-IRT` plugin.

### Legend
```mermaid
flowchart TB
  classDef alg fill:#ff8888,color:black
  classDef col fill:#00aaaa,color:black
  Algorithm[<strong>Algorithm Description</strong><br/>Algorithm Name<br/><i>Factory Name</i>]:::alg
  InputCollection(<strong>Input Collection Name</strong><br/>Input Collection Datatype):::col
  OutputCollection(<strong>Output Collection Name</strong><br/>Output Collection Datatype):::col
  InputCollection ==> Algorithm ==> OutputCollection
```

### Flowchart
```mermaid
flowchart TB
  classDef alg fill:#ff8888,color:black
  classDef col fill:#00aaaa,color:black

  %%-----------------
  %% Nodes
  %%-----------------

  subgraph Inputs
    SimHits(<strong>DRICHHits</strong><br/>MC dRICH photon hits<br/>edm4hep::SimTrackerHit):::col
  end

  subgraph Digitization
    DigiAlg[<strong>Digitization</strong><br/>PhotoMultiplierHitDigi<br/><i>PhotoMultiplierHitDigi_factory</i>]:::alg
    RawHits(<strong>DRICHRawHits</strong><br/>includes noise<br/>edm4eic::RawTrackerHit):::col
    HitAssocs(<strong>DRICHRawHitsAssociations</strong><br/>no noise<br/>edm4eic::MCRecoTrackerHitAssociation):::col
  end

  %%-----------------
  %% Edges
  %%-----------------

  SimHits ==> DigiAlg
  DigiAlg ==> RawHits
  DigiAlg ==> HitAssocs
```

## Data Model

### Digitized Hits
- All digitized hits, including noise hits, are stored as `edm4eic::RawTrackerHit` collections
- Association `edm4eic::MCRecoTrackerHitAssociation` stores the 1-N link from a digitized hit to the MC truth hits
  - each MC truth hit has a 1-1 relation to the original MC `opticalphoton` (or whatever particle caused the hit)
  - digitized noise hits will not have associated MC truth hits, and therefore do not appear in `edm4eic::MCRecoTrackerHitAssociation` collections
```mermaid
flowchart TB
  classDef col fill:#00aaaa,color:black
  classDef fn fill:#c3b091,color:black

  %% nodes
  Association(<strong>DRICHRawHitsAssociation</strong><br/>edm4eic::MCRecoTrackerHitAssociation):::col
  RawHitFn[rawHit]:::fn
  subgraph Digitized
    RawHit(edm4eic::RawTrackerHit):::col
  end
  SimHitsFn[simHits]:::fn
  subgraph Simulated MC Truth
    direction TB
    SimHit1(edm4hep::SimTrackerHit):::col
    SimHit2(edm4hep::SimTrackerHit):::col
    SimHit3(... additional MC hits and corresponding photons ...):::col
    MCParticleFn1[MCParticle]:::fn
    MCParticleFn2[MCParticle]:::fn
    Photon1(edm4hep::MCParticle):::col
    Photon2(edm4hep::MCParticle):::col
  end

  %% edges
  Association ==> RawHitFn ==> RawHit
  Association ==> SimHitsFn
  SimHitsFn ==> SimHit1 ==> MCParticleFn1 ==> Photon1
  SimHitsFn ==> SimHit2 ==> MCParticleFn2 ==> Photon2
  SimHitsFn ==> SimHit3
```
