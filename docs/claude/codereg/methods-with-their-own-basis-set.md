---
type: pitfall
title: "Whether a basis set is needed can depend on a theory detail, not on the theory alone"
area: codereg
paths: [data/client/cap/ORCA.edml, src/dsm/edsiimpl/DeckWriter.C, src/apps/calced/CalcEd.C, scripts/parsers/ai.orca, src/tdat/chemistry/MoAoBasis.C]
issues: [772]
---
`needsBasis="false"` in an `.edml` belongs to a theory. ORCA's -3c composites are
functionals of the DFT theories, so `<OwnBasisCategory>`, `<OwnBasisKey>` and
`<OwnBasisMethods>` name them. Ask `DeckWriter::needsBasis(code, theory, details)`,
not `JCode::theoryNeedsBasis`, wherever the details are at hand.
- The Editor drops a chosen basis set for such a method, but not for a submitted or
  imported calculation: the importer stores the method's real basis set (#898).
- `ai.orca` writes `PrintBasis`; with no basis set stored, the output is its only
  record (`MoAoBasis::printedBasis`).
- The list also stands in `orcatheory.dlg`, `orcatheory.py` and `IsComposite3c`.
