---
type: pitfall
title: "A copied example's thumbnail is Parameters/Thumbnail.jpeg, not at the top: the top-up must ignore it there"
area: codereg
paths: ["src/dsm/edsiimpl/StoredCalcCopy.C", "tools/examples/earlier_copies.py", "src/dsm/edsiimpl/ChemistryTask.C", "tests/apps/genchem_open_test.py"]
issues: [1434]
---
`ChemistryTask::setThumbnail` writes the rendered picture with
`VDoc::addConfiguration`, so it lands in the configuration folder
(`Parameters/Thumbnail.jpeg`). The import asks VizThumbnail for one after
every example copy, and the shipped `stored/` trees have none. A fingerprint
or file comparison that skips only a top-level `Thumbnail.jpeg` therefore
never matches a real copy: a 9.6.1 state upgraded to 9.8 kept all 135
examples as "not a copy ECCE made" although each one, minus its thumbnail,
was a line of `earlier-copies.txt`. Tests that build an old project from
the stored trees must add the thumbnail too (genchem_open_test.py does).
