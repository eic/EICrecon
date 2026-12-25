
## podio JEventSource Overview

This is the podio/edm4hep/edm4eic JANA plugin. This plugin is automatically
used by _eicrecon_ to read/write podio files. It may also be used with any
jana executable (including the generic _jana_ executable that comes with
JANA.) To use it with eicrecon to read in a podio file, you don't need to
do anything other than provide a podio file(s) on the command line:

~~~
eicrecon infile.root [infile2.root [infile3.root ...]]
~~~

To write to an output file, set the _podio:output_file_ configuration
parameter to the name of the output file.

~~~
eicrecon infile.root -Ppodio:output_file=outfile.root
~~~
_n.b. if you set the output file name to "1" it will use the name "podio_output.root"_

### Output compression
For the _root_ (TTree) and _rntuple_ output backends, the ROOT compression
setting can be selected (requires podio >= 1.10):

~~~
eicrecon infile.root -Ppodio:output_file=outfile.root -Ppodio:output_compression=505
~~~

The value is `100 * algorithm + level`, with algorithms 1 (zlib), 2 (LZMA),
4 (LZ4) and 5 (ZSTD), e.g. 101, 207, 404 or 505; 0 disables compression. If not
given, _root_ output uses 505 (ZSTD level 5, same as the RNTuple default) and
_rntuple_ output keeps the podio writer default. With podio < 1.10, the podio
writer defaults are always used (101 for _root_).

### Finding available collections
For _eicrecon_, there are direct command line options to list all available
object types/names which includes those in the input file. The podio plugin
itself also provides a mechanism to list only what is in the podio file.
To see a list of collections and their types contained in a file do this:

~~~
eicrecon -Ppodio:print_type_table=1 infile.root
...
Available Collections

Collection Name                      Data Type
-----------------------------------  -----------------------------------
MCParticles                          vector<edm4hep::MCParticleData>
EventHeader                          vector<edm4hep::EventHeaderData>
DIRCBarHits                          vector<edm4hep::SimTrackerHitData>
EcalEndcapNHits                      vector<edm4hep::SimCalorimeterHitData>
EcalEndcapNHitsContributions         vector<edm4hep::CaloHitContributionData>
EcalEndcapPHits                      vector<edm4hep::SimCalorimeterHitData>
EcalEndcapPHitsContributions         vector<edm4hep::CaloHitContributionData>
VertexBarrelHits                     vector<edm4hep::SimTrackerHitData>
DRICHHits                            vector<edm4hep::SimTrackerHitData>
TrackerBarrelHits                    vector<edm4hep::SimTrackerHitData>
TrackerEndcapHits1                   vector<edm4hep::SimTrackerHitData>
TrackerEndcapHits2                   vector<edm4hep::SimTrackerHitData>
MPGDTrackerBarrelHits1               vector<edm4hep::SimTrackerHitData>
TrackerEndcapHits3                   vector<edm4hep::SimTrackerHitData>
TrackerEndcapHits4                   vector<edm4hep::SimTrackerHitData>
MPGDTrackerBarrelHits2               vector<edm4hep::SimTrackerHitData>
TrackerEndcapHits5                   vector<edm4hep::SimTrackerHitData>
TrackerEndcapHits6                   vector<edm4hep::SimTrackerHitData>
GEMTrackerEndcapHits1                vector<edm4hep::SimTrackerHitData>
GEMTrackerEndcapHits2                vector<edm4hep::SimTrackerHitData>
GEMTrackerEndcapHits3                vector<edm4hep::SimTrackerHitData>
MRICHHits                            vector<edm4hep::SimTrackerHitData>
TOFBarrelHits                        vector<edm4hep::SimTrackerHitData>
EcalBarrelHits                       vector<edm4hep::SimCalorimeterHitData>
EcalBarrelHitsContributions          vector<edm4hep::CaloHitContributionData>
HcalBarrelHits                       vector<edm4hep::SimCalorimeterHitData>
HcalBarrelHitsContributions          vector<edm4hep::CaloHitContributionData>
HcalEndcapPHits                      vector<edm4hep::SimCalorimeterHitData>
HcalEndcapPHitsContributions         vector<edm4hep::CaloHitContributionData>
HcalEndcapNHits                      vector<edm4hep::SimCalorimeterHitData>
HcalEndcapNHitsContributions         vector<edm4hep::CaloHitContributionData>
B0PreshowerHits                      vector<edm4hep::SimTrackerHitData>
B0TrackerHits                        vector<edm4hep::SimTrackerHitData>
ZDCEcalHits                          vector<edm4hep::SimCalorimeterHitData>
ZDCEcalHitsContributions             vector<edm4hep::CaloHitContributionData>
ForwardOffMTrackerHits1              vector<edm4hep::SimTrackerHitData>
ForwardOffMTrackerHits2              vector<edm4hep::SimTrackerHitData>
ForwardOffMTrackerHits3              vector<edm4hep::SimTrackerHitData>
ForwardOffMTrackerHits4              vector<edm4hep::SimTrackerHitData>
ZDCHcalHits                          vector<edm4hep::SimCalorimeterHitData>
ZDCHcalHitsContributions             vector<edm4hep::CaloHitContributionData>
ForwardRomanPotHits1                 vector<edm4hep::SimTrackerHitData>
ForwardRomanPotHits2                 vector<edm4hep::SimTrackerHitData>
TaggerTracker1Hits                   vector<edm4hep::SimTrackerHitData>
TaggerCalorimeter1Hits               vector<edm4hep::SimCalorimeterHitData>
TaggerCalorimeter1HitsContributions  vector<edm4hep::CaloHitContributionData>
TaggerTracker2Hits                   vector<edm4hep::SimTrackerHitData>
TaggerCalorimeter2Hits               vector<edm4hep::SimCalorimeterHitData>
TaggerCalorimeter2HitsContributions  vector<edm4hep::CaloHitContributionData>
...
~~~

### Collections to write
You may specify which collections to write out using the
_podio:output_collections_ and _podio:output_exclude_collections_ configuration
parameters. To add collections on top of the default _podio:output_collections_ list
without re-specifying the whole list, use _podio:output_include_collections_:
~~~
eicrecon -Ppodio:output_include_collections=DRICHIrtParticles infile.root
~~~

### Testing
There may be certain instances where you would like to test an infinite stream of events, but
have a limited number of events in your root file. The _podio:run_forever_ flag will cause
the file to be repeatedly cycled over. For example:
~~~
eicrecon -Ppodio:run_forever=1 infile.root
~~~
Note that with this option set, only the first file will be read repeatedly. Any additional
files given on the command line will be ignored.
