<p align="center"><img src="docs/assets/mark.svg" alt="Arc Open Graphics" width="80" /></p>

# Support the open graphics stack

Optional support for Arc Open Graphics development: independent A770 driver work,
VR interoperability, test coverage, documentation and hardware testing.

**Wallet setup is pending. No project receiving addresses have been published yet.**
Payment links and QR codes will be added only after the maintainer supplies and
confirms the public receiving addresses and exact networks.

| Asset | Network | Receiving details | Status |
| --- | --- | --- | --- |
| Monero (XMR) | Monero mainnet | Awaiting project receiving address/subaddress | Requested; not enabled |
| XRP | XRP Ledger mainnet | Awaiting address and destination-tag requirement | Requested; not enabled |
| Bitcoin (BTC) | Bitcoin mainnet | Awaiting maintainer selection and receiving address | Suggested additional option; not enabled |

The machine-readable configuration is [donations.json](donations.json). Empty
addresses are intentional; there are no sample addresses that could be mistaken
for real project payment destinations.

## Privacy and wallet control

Receiving addresses can be public while spending keys and recovery phrases stay
private. Publishing an address here associates it with this GitHub project.

Monero provides built-in transaction privacy, but this is not a promise of complete
identity anonymity. Bitcoin transactions and XRP Ledger transactions are public;
creating a fresh project wallet does not make those ledgers private. A dedicated
project wallet separates project receiving details from a personal wallet without
claiming that all transaction links disappear.

Only public receiving details belong in this repository. Wallet seeds, private
spend keys, recovery phrases, private view keys and wallet files must stay out of
Git, issues, screenshots and chat.

For XRP, any required destination tag must be displayed with the address. The
maintainer must explicitly confirm whether a tag is required; it must not be guessed.

## Donation terms

Support is voluntary. It does not change the [MIT License](LICENSE), grant project
ownership or guarantee a feature, timeline, driver certification or support contract.
There is no required donation amount or investment offer.

## References

* [Monero: receiving and subaddresses](https://www.getmonero.org/get-started/accepting/)
* [Monero: transaction privacy](https://www.getmonero.org/get-started/what-is-monero/)
* [Bitcoin: public transactions and address privacy](https://bitcoin.org/en/protect-your-privacy)
* [XRP Ledger: public transactions and destination tags](https://xrpl.org/docs/concepts/transactions/source-and-destination-tags)
