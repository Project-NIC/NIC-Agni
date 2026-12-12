<div align="center">

# Contributing

**How a change comes into NIC-Agni.**

↑ [NIC-Agni](README.md)

</div>

---

NIC-Agni is a concept, and its pages are the design. This repository holds the published design;
the work goes on in a private repository and comes here in whole steps. A change is welcome all the
same: open an issue or a discussion with what you found, or a pull request against `main`. It is
read, taken into the work, and comes out with the next step, credited in its commit.

## What helps most

What is open is listed in [`STATUS.md`](STATUS.md#what-is-open).

## The pages

- **One page owns each fact.** A change goes into the page that owns it; another page may repeat
  it, never contradict it.
- **A page states the design alone:** what is, not what was or what else was weighed. What was set
  aside and why goes into [`WHY.md`](WHY.md); what is not yet decided into
  [`STATUS.md`](STATUS.md), *What is open*.
- **Every fact cites its source:** the datasheet with its revision, the standard, a measurement, or
  a sum in [`calc/`](calc/); and gives the figure as the source gives it.
- **The form:** English; lines of 100 characters at most outside tables and links; names as
  [`NAMES.md`](NAMES.md) has them. No prices and no stock: they change faster than the pages.
- **The three READMEs go together:** a change to `README.md` is made in `README.cs.md` and
  `README.ru.md` too, in the same place.
- **Links hold:** relative links and `#anchors` keep working; a moved section takes its links with
  it. `python3 tools/check.py` holds the links and the sums to each other.

## Licence

By contributing you agree that your contribution is licensed as the repository is: the software
under the MIT licence ([`LICENSE`](LICENSE)); the hardware design, the pages and the pictures under
the CERN-OHL-P v2 ([`LICENSE-HW`](LICENSE-HW)).
