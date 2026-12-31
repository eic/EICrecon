# Tracking

## Legend for workflow diagrams
- Blue boxes - data collection
- Orange boxes - factory / algorithm

## Conceptual diagram for track reconstruction
```mermaid
flowchart TB
  classDef alg fill:#f96;
  classDef col fill:#66ccff;

  SimHits(<strong>Simulation hits<br/> for tracking detectors</strong>):::col
  SimHits --> TrackDigi(<strong>Digitization</strong>):::alg
  TrackDigi --> RecHits(<strong>Digitized hits<br/> for tracking detectors</strong>):::col

  RecHits --> TrackSeeding(<strong> Track seeding):::alg
  TrackSeeding --> InitParams(<strong> Initial track parameters<br/> from seed triplet):::col

  RecHits --> CKFTracking(<strong> Combinatorial Kalman Filter<br/> for track finding and fitting):::alg
  InitParams --> CKFTracking
  CKFTracking --> ActsTracksUnsolved(<strong> Reconstructed tracks):::col

  ActsTracksUnsolved --> AmbiguitySolver(<strong> Track ambiguity resolution):::alg

  %% AmbiguitySolver --> ActsTracks(<strong> Final solved tracks):::col
  %% ActsTracks --> TypeConverter(<strong> Conversion of tracks<br/> to PODIO data type):::alg
  %% TypeConverter --> ReconstructedTracks(<strong> Reconstructed tracks<br/> in PODIO format):::col
  AmbiguitySolver --> ReconstructedTracks(<strong> Final Solved Tracks):::col

  ReconstructedTracks --> TrackProjector(<strong> Save predicted track states<br/> at each tracking layer):::alg
  TrackProjector --> TrackStates(<strong> Track parameters<br/> at each tracking layer):::col
  ReconstructedTracks --> TrackPropagator(<strong> Track propagation<br/> to calorimeters and PID detectors):::alg
  TrackPropagator --> PropagatedTracks(<strong> Projected track position and angle<br/> at calorimeters and PID detectors):::col
  ReconstructedTracks -->IterVertFind(<strong> Iterative Vertex finder<br/> and primary vertex fitter):::alg
  IterVertFind --> PrimVertices(<strong> Reconstructed primary vertex):::col
  ReconstructedTracks --> ParticleFactory(<strong> Copy reconstructed tracks<br/> to collection used for physics analyses):::alg
  ParticleFactory --> ReconstructedChargedParticles(<strong> Reconstructed charged particles<br/> used for physics analyses):::col

```

## Full diagram for track reconstruction

```mermaid
flowchart TB
  classDef alg fill:#f96;
  classDef col fill:#66ccff;
  subgraph Simulation output
    direction LR

    BVTXSimHits(<strong>Barrel Si vertex</strong>:<br/>VertexBarrelHits):::col
    BTRKSimHits(<strong>Barrel Si trk</strong>:<br/>SiBarrelHits):::col
    ECTRKSimHits(<strong>EndCap Si trk</strong>:<br/>TrackerEndcapHits):::col
    BMPGDSimHits(<strong>Barrel MPGD trk</strong>:<br/>MPGDBarrelHits):::col
    OBMPGDSimHits(<strong>Barrel MPGD Outer trk</strong>:<br/>OuterMPGDBarrelHits):::col
    ECNMPGDSimHits(<strong>Neg EndCap MPGD trk</strong>:<br/>BackwardMPGDEndcapHits):::col
    ECPMPGDSimHits(<strong>Pos EndCap MPGD trk</strong>:<br/>ForwardMPGDEndcapHits):::col
    BTOFSimHits(<strong>Barrel TOF</strong>:<br/>TOFBarrelHits):::col
    ECTOFSimHits(<strong>EndCap TOF</strong>:<br/>TOFEndcapHits):::col
  end

  subgraph Hit digitization
    BVTXSimHits --> TrackerDigi1[SiliconTrackerDigi]:::alg
    TrackerDigi1 --> VertexBarrelRawHits(SiBarrelVertexRawHits):::col
    VertexBarrelRawHits --> TrackerHitReconstruction1[TrackerHitReconstruction]:::alg
    TrackerHitReconstruction1 --> VertexBarrelRecHits(SiBarrelVertexRecHits):::col

    BTRKSimHits -->  TrackerDigi2[SiliconTrackerDigi]:::alg
    TrackerDigi2 --> TrackerBarrelRawHits(SiBarrelRawHits):::col
    TrackerBarrelRawHits --> TrackerHitReconstruction2[TrackerHitReconstruction]:::alg
    TrackerHitReconstruction2 --> TrackerBarrelRecHits(SiBarrelTrackerRecHits):::col

    ECTRKSimHits -->  TrackerDigi3[SiliconTrackerDigi]:::alg
    TrackerDigi3 --> TrackerEndcapRawHits(SiEndcapTrackerRawHits):::col
    TrackerEndcapRawHits --> TrackerHitReconstruction3[TrackerHitReconstruction]:::alg
    TrackerHitReconstruction3 --> TrackerEndcapRecHits(SiEndcapTrackerRecHits):::col

    BMPGDSimHits -->   MPGDTrackerBarrelDigi[SiliconTrackerDigi]:::alg
    MPGDTrackerBarrelDigi --> MPGDTrackerBarrelRawHits(MPGDBarrelRawHits):::col
    MPGDTrackerBarrelRawHits --> MPGDTrackerBarrelReconstruction[TrackerHitReconstruction]:::alg
    MPGDTrackerBarrelReconstruction --> MPGDTrackerBarrelRecHits(MPGDBarrelRecHits):::col

    OBMPGDSimHits -->   MPGDTrackerOutBarrelDigi[SiliconTrackerDigi]:::alg
    MPGDTrackerOutBarrelDigi --> MPGDTrackerOutBarrelRawHits(OuterMPGDBarrelRawHits):::col
    MPGDTrackerOutBarrelRawHits --> MPGDTrackerOutBarrelReconstruction[TrackerHitReconstruction]:::alg
    MPGDTrackerOutBarrelReconstruction --> MPGDTrackerOutBarrelRecHits(OuterMPGDBarrelRecHits):::col

    ECNMPGDSimHits -->   MPGDTrackerECNDigi[SiliconTrackerDigi]:::alg
    MPGDTrackerECNDigi --> MPGDTrackerECNRawHits(BackwardMPGDEndcapRawHits):::col
    MPGDTrackerECNRawHits --> MPGDTrackerECNReconstruction[TrackerHitReconstruction]:::alg
    MPGDTrackerECNReconstruction --> MPGDTrackerECNRecHits(BackwardMPGDEndcapRecHits):::col

    ECPMPGDSimHits -->   MPGDTrackerECPDigi[SiliconTrackerDigi]:::alg
    MPGDTrackerECPDigi --> MPGDTrackerECPRawHits(ForwardMPGDEndcapRawHits):::col
    MPGDTrackerECPRawHits --> MPGDTrackerECPReconstruction[TrackerHitReconstruction]:::alg
    MPGDTrackerECPReconstruction --> MPGDTrackerECPRecHits(ForwardMPGDEndcapRecHits):::col

    BTOFSimHits --> BTOFTrackerDigi[SiliconTrackerDigi]:::alg
    BTOFTrackerDigi --> BTOFRawHits(TOFBarrelRawHits):::col
    BTOFRawHits --> BTOFHitReconstruction[TrackerHitReconstruction]:::alg
    BTOFHitReconstruction --> BTOFRecHits(TOFBarrelRawHits):::col

    ECTOFSimHits --> ECTOFTrackerDigi[SiliconTrackerDigi]:::alg
    ECTOFTrackerDigi --> ECTOFRawHits(TOFEndcapRawHits):::col
    ECTOFRawHits --> ECTOFHitReconstruction[TrackerHitReconstruction]:::alg
    ECTOFHitReconstruction --> ECTOFRecHits(TOFEndcapRecHits):::col

    TrackerHitsCollector[CollectionCollector]:::alg

    VertexBarrelRecHits --> TrackerHitsCollector
    TrackerBarrelRecHits --> TrackerHitsCollector
    TrackerEndcapRecHits --> TrackerHitsCollector
    MPGDTrackerBarrelRecHits --> TrackerHitsCollector
    MPGDTrackerOutBarrelRecHits --> TrackerHitsCollector
    MPGDTrackerECNRecHits --> TrackerHitsCollector
    MPGDTrackerECPRecHits --> TrackerHitsCollector
    BTOFRecHits --> TrackerHitsCollector
    ECTOFRecHits --> TrackerHitsCollector

    TrackerHitsCollector --> CentralTrackingRecHits:::col
  end

  subgraph Track finding & fitting
    CentralTrackingRecHits --> TrackerHitsConverter[TrackerMeasurementFromHits]:::alg
    TrackerHitsConverter --> TrackerHitsOnSurface[CentralTrackerMeasurements]:::col

    TrackSeeding --> SeedParameters[CentralTrackSeedingResults]:::col
    CentralTrackingRecHits --> TrackSeeding[TrackSeeding]:::alg

    CKFTracking:::alg
    SeedParameters --> CKFTracking
    TrackerHitsOnSurface --> CKFTracking
    CKFTracking --> UnfilteredActsTracks[CentralCKFActsTracksUnfiltered]:::col

    AmbiguitySolver:::alg
    UnfilteredActsTracks --> AmbiguitySolver
    TrackerHitsOnSurface --> AmbiguitySolver
    AmbiguitySolver --> CentralCKFActsTracks:::col
    AmbiguitySolver --> CentralCKFActsTrajectories:::col

    ActsToTracks:::alg
    CentralCKFActsTrajectories --> ActsToTracks
    TrackerHitsOnSurface --> ActsToTracks
    ActsToTracks --> CentralCKFTracks:::col
    ActsToTracks --> CentralCKFTrajectories:::col
    ActsToTracks --> CentralCKFTrackParameters:::col
    ActsToTracks --> CentralCKFTrackAssociations:::col
  end

```

## Full diagram for track states, track projections, and primary vertexing
```mermaid
flowchart TB
  classDef alg fill:#f96;
  classDef col fill:#66ccff;

subgraph Reconstructed Tracking Info
  direction LR

  CentralCKFActsTrajectories(<strong>CentralCKFActsTrajectories):::col
  CentralCKFTracks(<strong>CentralCKFTracks):::col
  ReconstructedChargedParticles(<strong>ReconstructedChargedParticles):::col
  CentralCKFActsTracks(<strong>CentralCKFActsTracks):::col
end

subgraph Projections and Vertexing
    TrackProjector:::alg
    CentralCKFActsTrajectories --> TrackProjector
    CentralCKFTracks --> TrackProjector
    TrackProjector --> CentralTrackSegments:::col

    IterativeVertexFinder:::alg
    CentralCKFActsTrajectories --> IterativeVertexFinder
    ReconstructedChargedParticles --> IterativeVertexFinder
    IterativeVertexFinder --> CentralTrackVertices:::col

    EventT0FromVertex:::alg
    CentralTrackVertices --> EventT0FromVertex
    EventT0FromVertex --> CentralTrackVerticesEventT0:::col

    TrackPropagation:::alg
    CentralCKFActsTracks --> TrackPropagation
    CentralCKFActsTrajectories --> TrackPropagation
    TrackPropagation --> CalorimeterTrackProjections:::col
  end

```

## Full diagram for idealized track reconstruction using truth seeding
```mermaid
flowchart TB
  classDef alg fill:#f96;
  classDef col fill:#66ccff;
  subgraph Simulation output
    direction LR

    BVTXSimHits(<strong>Barrel Si vertex</strong>:<br/>VertexBarrelHits):::col
    BTRKSimHits(<strong>Barrel Si trk</strong>:<br/>SiBarrelHits):::col
    ECTRKSimHits(<strong>EndCap Si trk</strong>:<br/>TrackerEndcapHits):::col
    BMPGDSimHits(<strong>Barrel MPGD trk</strong>:<br/>MPGDBarrelHits):::col
    OBMPGDSimHits(<strong>Barrel MPGD Outer trk</strong>:<br/>OuterMPGDBarrelHits):::col
    ECNMPGDSimHits(<strong>Neg EndCap MPGD trk</strong>:<br/>BackwardMPGDEndcapHits):::col
    ECPMPGDSimHits(<strong>Pos EndCap MPGD trk</strong>:<br/>ForwardMPGDEndcapHits):::col
    BTOFSimHits(<strong>Barrel TOF</strong>:<br/>TOFBarrelHits):::col
    ECTOFSimHits(<strong>EndCap TOF</strong>:<br/>TOFEndcapHits):::col
  end

  subgraph Hit digitization
    BVTXSimHits --> TrackerDigi1[SiliconTrackerDigi]:::alg
    TrackerDigi1 --> VertexBarrelRawHits(SiBarrelVertexRawHits):::col
    VertexBarrelRawHits --> TrackerHitReconstruction1[TrackerHitReconstruction]:::alg
    TrackerHitReconstruction1 --> VertexBarrelRecHits(SiBarrelVertexRecHits):::col

    BTRKSimHits -->  TrackerDigi2[SiliconTrackerDigi]:::alg
    TrackerDigi2 --> TrackerBarrelRawHits(SiBarrelRawHits):::col
    TrackerBarrelRawHits --> TrackerHitReconstruction2[TrackerHitReconstruction]:::alg
    TrackerHitReconstruction2 --> TrackerBarrelRecHits(SiBarrelTrackerRecHits):::col

    ECTRKSimHits -->  TrackerDigi3[SiliconTrackerDigi]:::alg
    TrackerDigi3 --> TrackerEndcapRawHits(SiEndcapTrackerRawHits):::col
    TrackerEndcapRawHits --> TrackerHitReconstruction3[TrackerHitReconstruction]:::alg
    TrackerHitReconstruction3 --> TrackerEndcapRecHits(SiEndcapTrackerRecHits):::col

    BMPGDSimHits -->   MPGDTrackerBarrelDigi[SiliconTrackerDigi]:::alg
    MPGDTrackerBarrelDigi --> MPGDTrackerBarrelRawHits(MPGDBarrelRawHits):::col
    MPGDTrackerBarrelRawHits --> MPGDTrackerBarrelReconstruction[TrackerHitReconstruction]:::alg
    MPGDTrackerBarrelReconstruction --> MPGDTrackerBarrelRecHits(MPGDBarrelRecHits):::col

    OBMPGDSimHits -->   MPGDTrackerOutBarrelDigi[SiliconTrackerDigi]:::alg
    MPGDTrackerOutBarrelDigi --> MPGDTrackerOutBarrelRawHits(OuterMPGDBarrelRawHits):::col
    MPGDTrackerOutBarrelRawHits --> MPGDTrackerOutBarrelReconstruction[TrackerHitReconstruction]:::alg
    MPGDTrackerOutBarrelReconstruction --> MPGDTrackerOutBarrelRecHits(OuterMPGDBarrelRecHits):::col

    ECNMPGDSimHits -->   MPGDTrackerECNDigi[SiliconTrackerDigi]:::alg
    MPGDTrackerECNDigi --> MPGDTrackerECNRawHits(BackwardMPGDEndcapRawHits):::col
    MPGDTrackerECNRawHits --> MPGDTrackerECNReconstruction[TrackerHitReconstruction]:::alg
    MPGDTrackerECNReconstruction --> MPGDTrackerECNRecHits(BackwardMPGDEndcapRecHits):::col

    ECPMPGDSimHits -->   MPGDTrackerECPDigi[SiliconTrackerDigi]:::alg
    MPGDTrackerECPDigi --> MPGDTrackerECPRawHits(ForwardMPGDEndcapRawHits):::col
    MPGDTrackerECPRawHits --> MPGDTrackerECPReconstruction[TrackerHitReconstruction]:::alg
    MPGDTrackerECPReconstruction --> MPGDTrackerECPRecHits(ForwardMPGDEndcapRecHits):::col

    BTOFSimHits --> BTOFTrackerDigi[SiliconTrackerDigi]:::alg
    BTOFTrackerDigi --> BTOFRawHits(TOFBarrelRawHits):::col
    BTOFRawHits --> BTOFHitReconstruction[TrackerHitReconstruction]:::alg
    BTOFHitReconstruction --> BTOFRecHits(TOFBarrelRawHits):::col

    ECTOFSimHits --> ECTOFTrackerDigi[SiliconTrackerDigi]:::alg
    ECTOFTrackerDigi --> ECTOFRawHits(TOFEndcapRawHits):::col
    ECTOFRawHits --> ECTOFHitReconstruction[TrackerHitReconstruction]:::alg
    ECTOFHitReconstruction --> ECTOFRecHits(TOFEndcapRecHits):::col

    TrackerHitsCollector[CollectionCollector]:::alg

    VertexBarrelRecHits --> TrackerHitsCollector
    TrackerBarrelRecHits --> TrackerHitsCollector
    TrackerEndcapRecHits --> TrackerHitsCollector
    MPGDTrackerBarrelRecHits --> TrackerHitsCollector
    MPGDTrackerOutBarrelRecHits --> TrackerHitsCollector
    MPGDTrackerECNRecHits --> TrackerHitsCollector
    MPGDTrackerECPRecHits --> TrackerHitsCollector
    BTOFRecHits --> TrackerHitsCollector
    ECTOFRecHits --> TrackerHitsCollector

    TrackerHitsCollector --> CentralTrackingRecHits:::col
  end

  subgraph Simulation output
    MCParticles:::col
  end

  subgraph Track finding & fitting
    CentralTrackingRecHits ---> TrackerHitsConverter[TrackerMeasurementFromHits]:::alg
    TrackerHitsConverter ---> TrackerHitsOnSurface[CentralTrackerMeasurements]:::col

    MCParticles --> TrackParamTruthInit:::alg
    TrackParamTruthInit --> TrackerTruthSeeds:::col

    TrackerTruthSeeds --> SubDivideCollection:::alg
    SubDivideCollection --> CentralTrackerTruthSeeds:::col

    CKFTracking:::alg
    TrackerHitsOnSurface --> CKFTracking
    CentralTrackerTruthSeeds --> CKFTracking
    CKFTracking --> UnfilteredActsTracks[CentralCKFTruthSeededActsTracksUnfiltered]:::col

    AmbiguitySolver:::alg
    UnfilteredActsTracks --> AmbiguitySolver
    TrackerHitsOnSurface --> AmbiguitySolver
    AmbiguitySolver --> CentralCKFActsTrajectories[CentralTruthSeededCKFActsTrajectories]:::col
    AmbiguitySolver --> CentralCKFActsTracks[CentralTruthSeededCKFActsTracks]:::col

    ActsToTracks:::alg
    CentralCKFActsTrajectories --> ActsToTracks
    TrackerHitsOnSurface --> ActsToTracks
    ActsToTracks --> CentralCKFTruthSeededTracks:::col
    ActsToTracks --> CentralCKFTruthSeededTrajectories:::col
    ActsToTracks --> CentralCKFTruthSeededTrackParameters:::col
    ActsToTracks --> CentralCKFTruthSeededTrackAssociations:::col

  end

```

## Full diagram for B0 track reconstruction
In progress...

## Description of collections
- MCParticles ([edm4hep::MCParticle](https://github.com/key4hep/EDM4hep/blob/v00-99-02/edm4hep.yaml#L230-L258)) -- Monte Carlo particle
- SimTrackerHits ([edmhep::SimTrackerHit](https://github.com/key4hep/EDM4hep/blob/v00-99-02/edm4hep.yaml#L296-L333)) -- Simulated tracker hit (e.g. VertexBarrelHits)
- RawTrackerHits ([edm4eic::RawTrackerHit](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L372-L379)) -- Raw (digitized) tracker hit (e.g. SiBarrelVertexRawHits)
- TrackerHits ([edm4eic::TrackerHit](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L381-L393)) -- Tracker hit reconstructed from RawTrackerHit (e.g. SiBarrelVertexRecHits, CentralTrackingRecHits)
- CentralTrackerMeasurements ([edm4eic::Measurement2D](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L395-L406)) -- 2D measurement (on an arbitrary surface)
- CentralTrackSeedingResults ([edm4eic::TrackSeed](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L408-L416)) -- Track seed information
- CentralCKFTracks ([edm4eic::Track](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L453-L471)) -- Reconstructed track information and link to trajectory
- CentralCKFTrajectories ([edm4eic::Trajectory](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L453-L471)) -- Track quality information and link to track parameters
- CentralCKFTrackParameters ([edm4eic::TrackParameters](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L438-L450)] -- Reconstructed track parameters
- CentralCKFTrackAssociations ([edm4eic::MCRecoTrackParticleAssociation](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L555-L564)) -- Hit-based association between reconstructed track and MCParticle (see below)
- ReconstructedChargedParticles ([edm4eic::ReconstructedParticle](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L231-L263)) -- Reconstructed particle based on reconstructed track
- ReconstructedChargedParticleAssociations ([edm4eic::MCRecoParticleAssociation](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L533-L542)) -- Copy of CentralCKFTrackAssociations to associate ReconstructedChargedParticle and MCParticle
- CentralTrackSegments ([edm4eic::TrackSegment](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L473-L482)) -- Track segment with link to track information at various tracking detector layers ([edm4eic::TrackPoint](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L159-L174))
- CentralTrackVertices ([edm4eic::Vertex](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L159-L174)) -- Reconstructed primary vertex (vertices)
- CentralTrackVerticesEventT0 ([edm4eic::Vertex](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L159-L174)) -- Event time t0 estimated from the z of the primary vertex in CentralTrackVertices (see below)
- CalorimeterTrackProjections ([edm4eic::TrackSegment](https://github.com/eic/EDM4eic/blob/v8.2.0/edm4eic.yaml#L473-L482)) -- Track projection at calorimeter detectors

## Weights of track associations

The associations (and links) of a track to MCParticles are based on the hits on its measurements:
- The weight is the fraction of the hits that come from the particle. A hit with contributions
  from several particles is shared equally among them.
- The fraction of hits without truth (e.g. noise hits) is the weight of one additional entry
  without a particle. The weights of a track therefore sum to 1.
- There are no associations in events without any truth information.

The entries without a particle are propagated to the associations of the reconstructed charged
particles. They are stored with a negative index (-1 or -2) and must be skipped when looking up
the particle: in C++ `getSim().isAvailable()` is `false`, and in Python a negative index silently
returns a particle from the end of `MCParticles`.

## Seed segment alignment cut (`deltaThetaMax`)

The `TrackSeeding` algorithm supports two Acts back-ends, selected with `seedingMethod`: the
legacy `Acts::SeedFinderOrthogonal` (`orthogonal`, Acts <= 46) and the Seeding2
`Acts::TripletSeeder` (`seeding2`, Acts >= 45.3, default). Both form triplets from the same
doublet cuts (`deltaR*`, `collisionRegion*`, `cotThetaMax`, `deltaPhiMax`), the same
pT-dependent multiple-scattering window on the r-z slopes, and the same `impactMax` cut.
The Orthogonal seeder additionally applies a hard-coded cut on the alignment of the two seed
segments in the r-z plane: with `theta = atan2(dr, dz)`, triplets with
`|theta(bottom->middle) - theta(middle->top)| > 5 mrad` are rejected. Seeding2 has no
equivalent cut. With the ePIC configuration (`minPt` is 3.7 MeV, so the fixed scattering and
helix-radius cuts are not binding), the remaining scattering window is 4 to 13 times looser than
5 mrad for pT < 2 GeV, and Seeding2 produces 60% to 80% more seeds. The extra seeds are
isolated triplets (no compatible second top hit), mostly in the barrel and at low momentum, and
they do not lead to additional tracks.

A histogram of this quantity for the 100-event DIS CI sample used by the capybara
Seeding/Seeding2 comparison (`rec_dis_18x275_minQ2=0_craterlake_18x275`) is shown in
[PR #3041](https://github.com/eic/EICrecon/pull/3041): the Orthogonal distribution ends at
exactly 5 mrad, 47% of the Seeding2 seeds lie above it, and below 5 mrad the two seeders agree
bin by bin.

`TrackSeeding` therefore applies the same cut in the Seeding2 path through
`Acts::BroadTripletSeedFilter::Config::experimentCuts` (`Acts::ITripletSeedCuts::singleSeedCut`),
controlled by the parameter `deltaThetaMax` (default 0.005 rad):

```
-PTRACKING:CentralTrackSeeds:deltaThetaMax=0.005   # default, reproduces the Orthogonal behavior
-PTRACKING:CentralTrackSeeds:deltaThetaMax=0       # disable (<= 0), rely on the scattering window only
```

Two small differences with respect to the Orthogonal implementation remain: the cut is applied
after the compatible-seed weight has been computed, so a top candidate that fails the cut can
still contribute to the weight of a neighbouring seed, and the parameter has no effect with
`seedingMethod=orthogonal`, where the 5 mrad value is fixed inside Acts.

## Event time from the primary vertex (`EventT0FromVertex`)

Pass-1 tracking is space-only: the seeds have time 0 and no measurement constrains time, so the
time of the `CentralTrackVertices` vertices carries no information. The vertex z does: in the
colliding bunches the collision time and position are correlated, and for a short electron bunch
against a long proton bunch the collision time is close to a linear function of z.
`EventT0FromVertex` uses this to estimate the event time t0, for example as a time prior for
time-aware tracking.

It takes the primary vertex of the input collection (most associated particles, then lowest
chi2/ndf, then lowest index, so the choice does not depend on threading) and writes one
`edm4eic::Vertex` to `CentralTrackVerticesEventT0`: a copy of that vertex with

```
t0       = timeOffset + timeVsZSlope * (z - zReference)                       -> position.t [ns]
sigma_t0 = sqrt(intrinsicTimeResolution^2 + timeVsZSlope^2 * sigma_z^2)       -> positionError.tt [ns^2]
cov(t, i) = timeVsZSlope * cov(z, i), i = x, y, z                             -> positionError.xt, yt, zt
```

Events without a vertex get an empty collection.

**t0 is relative to the bunch crossing.** The algorithm gives the collision time relative to the
nominal time at which the bunch centres cross at z = 0, and takes that crossing to be at t = 0. This
holds for single-event (signal-only) simulation, where the defaults and the 23 ps resolution below
were measured. EICrecon has no bunch-crossing time: hit times are absolute times in the event or
time frame. In time-frame or signal-background-merged samples the signal collision sits at an
arbitrary time in the frame (`SignalBackgroundMerger` draws it uniformly within the frame), so
`position.t` is off by that time and `positionError.tt` greatly understates the error. In such
samples t0 is only usable after adding the crossing time from another source (the accelerator
clock in data, or a coarse track-time estimate matched to a crossing). Do not use it there as an
absolute time prior.

| Parameter | Default | Unit |
|-----------|---------|------|
| `timeOffset` | 0 | ns |
| `timeVsZSlope` | -3.27e-3 | ns/mm |
| `zReference` | 0 | mm |
| `intrinsicTimeResolution` | 0.023 | ns |

```
-Ptracking:CentralTrackVerticesEventT0:timeVsZSlope=-3.27e-3
```

The defaults were fitted to pythia8 DIS NC 10x100 GeV, minQ2=10, with beam effects
(`beamEffects_xAngle=-0.025_hiDiv`, bunch lengths 7 mm for electrons and 70 mm for protons):
the true collision time against the reconstructed vertex z gives a slope of
-3.269 +- 0.019 ps/mm (about -1/c), an offset of 0.04 +- 0.68 ps and a residual width of 23 ps.
At fixed z the collision time still varies by 23 ps (the same with true z), so this is the
resolution z alone can give; the vertex z resolution (about 50 um, i.e. 0.2 ps) is negligible.
On an independent sample the t0 residual has a core width of 21 +- 1 ps (RMS 23 ps) and the
pull a width of 0.9 to 1.0, against a 120 ps spread of the event time without any t0. The
correlation depends on the bunch lengths: with equal electron and proton bunch lengths z carries
no time information. For bunch lengths sigma_e and sigma_p, the slope is about
-(sigma_p^2 - sigma_e^2) / ((sigma_p^2 + sigma_e^2) c) and the spread at fixed z about
sigma_e sigma_p / (c sqrt(sigma_e^2 + sigma_p^2)), which is close to sigma_e / c.

Measured at generator level (50k events per setting, pythia8 DIS NC, minQ2=10,
`beamEffects_xAngle=-0.025_hiDiv`):

| Beam | sigma_e, sigma_p [mm] | `timeVsZSlope` [ps/mm] | spread at fixed z [ps] | event time RMS [ps] |
|------|-----------------------|------------------------|------------------------|---------------------|
| 5x41   | 7.1, 74.9 | -3.277 | 23.3 | 125 |
| 5x100  | 7.0, 69.7 | -3.268 | 23.2 | 117 |
| 10x100 | 7.1, 69.9 | -3.267 | 23.3 | 117 |
| 10x275 | 7.1, 59.9 | -3.244 | 23.1 | 101 |
| 18x275 | 9.0, 60.0 | -3.188 | 29.6 | 101 |

The defaults suit all of these settings for t0 itself: the largest slope difference
(18x275) adds about 2.5 ps in quadrature. At 18x275 the longer electron bunch gives a 30 ps
spread, so set `intrinsicTimeResolution=0.030` there, or the quoted uncertainty is about 25% too
small (pull width about 1.3):

```
-Ptracking:CentralTrackVerticesEventT0:intrinsicTimeResolution=0.030
```

Other settings (high-acceptance optics, nuclear beams) need their own parameters.
`src/scripts/event_t0_from_vertex.py` measures them at generator level from HepMC3 tree files
(`beam`), fits them from eicrecon output with `MCParticles` and `CentralTrackVertices` (`fit`),
and checks the result (`validate`).

In all of these settings the vertex x also carries time information (crab crossing): a linear x
term would lower the spread at fixed z to 14-20 ps. `EventT0FromVertex` uses z only.

## Acts information
- [Instructions for creating Acts Material Map](https://github.com/eic/epic/tree/main/scripts/material_map#material-map-for-acts)
- [Acts flags](flags/acts.md ':include')
