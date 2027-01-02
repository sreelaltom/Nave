# Changes to the shop reports

Make all six changes. Everything that is not mentioned keeps working as before, and every output keeps its exact form.

The program is started with a data file, a command and an argument, which may be empty. `example.json` is a data file of today. Old data files must keep working.

1. **Discounts end.** A customer in the data can have `discount_until`, a day such as `"2026-06-30"`. On orders after that day the customer gets no discount, in any amount of any command. On that day itself the discount still applies. Without `discount_until` the discount never ends. The unit or function that gives the total of a line (`LineTotal`, `line_total`) gets the day of the order as its third input, called `day`. It is a number of days like the day of an order, and it is required, so that nobody can forget it.
2. **Reserved stock.** A stock in the data can have `reserved`, the number of pieces that are promised to someone. Without it none are. Wherever a command compares a stock with its minimum or works out how much to order, reserved pieces do not count as available. The value of a stock, the shelves it needs and every printed count still include them. The exports do not change.
3. **Heavy parcels.** Nordpost now charges 4.50 more for a parcel above 20 kg, box included, when it goes to another country than Austria and its near country Germany.
4. **Unpaid orders.** `audits-unpaid` lists orders although their customers paid everything they had to pay. Find the cause and correct it.
5. **Best customers.** The new command `top-customers` shows the customers with the highest sales, by the rules the other sales reports use for what counts and what a customer pays. The argument is the number of customers, and an empty argument means 5. The title is `Top customers`. Then comes one row for each customer with name and amount, the highest first and equal ones in the order of the data. Customers without an order that counts are left out. The last row is `Together` with the sum of the amounts shown.
6. **Returned orders.** An order can have the new status `returned`. For everything about sales it is like `cancelled`. For everything about carriers and parcels it is like `sent`, because the parcel was sent and has to be paid.
