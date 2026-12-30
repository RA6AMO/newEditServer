\set ON_ERROR_STOP on

BEGIN;

CREATE FUNCTION pg_temp.stock_test_ok(p jsonb, label text) RETURNS jsonb
LANGUAGE plpgsql AS $$
DECLARE
    r jsonb;
BEGIN
    r := public.workshop_stock(p);
    IF r ? 'error' THEN
        RAISE EXCEPTION 'stock.sql FAIL [%]: неожиданная ошибка: %', label, r->>'error';
    END IF;
    RETURN r;
END;
$$;

CREATE FUNCTION pg_temp.stock_test_error(p jsonb, expected text, label text) RETURNS void
LANGUAGE plpgsql AS $$
DECLARE
    r jsonb;
BEGIN
    r := public.workshop_stock(p);
    IF r->>'error' IS DISTINCT FROM expected THEN
        RAISE EXCEPTION 'stock.sql FAIL [%]: ожидалась ошибка "%", получено "%"',
            label, expected, coalesce(r->>'error', r::text);
    END IF;
END;
$$;

DO $test$
DECLARE
    prefix text := '__stock_test_' || pg_backend_pid() || '_' || txid_current();
    m1 text := prefix || '_machine_1';
    m2 text := prefix || '_machine_2';
    m1r text := prefix || '_machine_1_renamed';
    e1 text := prefix || '_employee_1';
    e1r text := prefix || '_employee_1_renamed';
    e2 text := prefix || '_employee_2';
    f1 text := prefix || '_fixture_1';
    fkind text := prefix || '_kind';
    fkey text;
    machine1_id bigint;
    emp1_id bigint;
    emp2_id bigint;
    fid bigint;
    d1_id bigint;
    d2_id bigint;
    bad_qty constant text := 'Укажите положительное количество';
    not_found constant text := 'Позиция не найдена';
    bad_fields constant text := 'Проверьте поля и обновите данные';
    r jsonb;
BEGIN
    -- Отдельные детали для проверки связей; всё будет откачено в конце.
    INSERT INTO details_catalog(name, part_number)
    VALUES (prefix || '_detail_1', prefix || '_D1') RETURNING id INTO d1_id;
    INSERT INTO details_catalog(name, part_number)
    VALUES (prefix || '_detail_2', prefix || '_D2') RETURNING id INTO d2_id;

    -- Создание станков и сотрудников.
    PERFORM pg_temp.stock_test_ok(
        jsonb_build_object('action','machine','name',m1), 'создание станка 1');
    PERFORM pg_temp.stock_test_ok(
        jsonb_build_object('action','machine','name',m2), 'создание станка 2');
    SELECT id INTO machine1_id FROM stock_machine WHERE name = m1;
    IF machine1_id IS NULL THEN
        RAISE EXCEPTION 'stock.sql FAIL: станок 1 не создан';
    END IF;

    PERFORM pg_temp.stock_test_ok(
        jsonb_build_object('action','employee','name',e1), 'создание сотрудника 1');
    PERFORM pg_temp.stock_test_ok(
        jsonb_build_object('action','employee','name',e2), 'создание сотрудника 2');
    SELECT id INTO emp1_id FROM stock_employee WHERE name = e1;
    SELECT id INTO emp2_id FROM stock_employee WHERE name = e2;
    IF emp1_id IS NULL OR emp2_id IS NULL THEN
        RAISE EXCEPTION 'stock.sql FAIL: сотрудники не созданы';
    END IF;

    -- Ошибки переименования/создания станков.
    PERFORM pg_temp.stock_test_error(
        jsonb_build_object('action','machine','name',m1),
        'Такой станок уже есть', 'станок: дубликат при создании');
    PERFORM pg_temp.stock_test_error(
        jsonb_build_object('action','machine','name','   '),
        bad_fields, 'станок: пустое имя');
    PERFORM pg_temp.stock_test_error(
        jsonb_build_object('action','machine','id',-1,'name',prefix || '_ghost_machine'),
        bad_fields, 'станок: переименование несуществующего');
    PERFORM pg_temp.stock_test_error(
        jsonb_build_object('action','machine','id',machine1_id,'name',m2),
        'Такой станок уже есть', 'станок: переименование в дубликат');
    IF (SELECT name FROM stock_machine WHERE id = machine1_id) <> m1 THEN
        RAISE EXCEPTION 'stock.sql FAIL: имя станка изменилось после ошибки дубликата';
    END IF;

    -- Ошибки изменения сотрудника.
    PERFORM pg_temp.stock_test_error(
        jsonb_build_object('action','employee','name','   '),
        bad_fields, 'сотрудник: пустое имя при создании');
    PERFORM pg_temp.stock_test_error(
        jsonb_build_object('action','employee','name',prefix || '_bad_user_employee','user_id',-1),
        bad_fields, 'сотрудник: несуществующий пользователь');
    PERFORM pg_temp.stock_test_error(
        jsonb_build_object('action','employee','id',-1,'name',prefix || '_ghost_employee'),
        'Сотрудник не найден', 'сотрудник: изменение несуществующего');
    PERFORM pg_temp.stock_test_error(
        jsonb_build_object('action','employee','id',emp1_id,'name','   '),
        bad_fields, 'сотрудник: пустое имя при изменении');
    PERFORM pg_temp.stock_test_error(
        jsonb_build_object('action','employee','id',emp1_id,'name',e1,'user_id',-1),
        bad_fields, 'сотрудник: привязка несуществующего пользователя');

    PERFORM pg_temp.stock_test_ok(
        jsonb_build_object('action','employee','id',emp1_id,'name',e1r),
        'сотрудник: переименование');
    IF (SELECT name FROM stock_employee WHERE id = emp1_id) <> e1r THEN
        RAISE EXCEPTION 'stock.sql FAIL: сотрудник не переименован';
    END IF;

    -- Создание оснастки и проверка связей с деталями.
    PERFORM pg_temp.stock_test_ok(jsonb_build_object(
        'action','fixture','name',f1,'section','Универсальная',
        'kind',fkind,'unit','шт.','code',prefix || '_code',
        'details',jsonb_build_array(d1_id)
    ), 'оснастка: создание');
    SELECT id INTO fid FROM stock_fixture WHERE name = f1;
    IF fid IS NULL THEN
        RAISE EXCEPTION 'stock.sql FAIL: оснастка не создана';
    END IF;
    fkey := 'fixture:' || fid;

    IF (SELECT count(*) FROM stock_fixture_detail WHERE fixture_id = fid) <> 1
       OR NOT EXISTS (SELECT FROM stock_fixture_detail
                      WHERE fixture_id = fid AND detail_id = d1_id) THEN
        RAISE EXCEPTION 'stock.sql FAIL: начальные связи с деталями не записаны';
    END IF;

    -- Успешное изменение связей: дубликат d1 не должен создать вторую строку.
    PERFORM pg_temp.stock_test_ok(jsonb_build_object(
        'action','fixture','id',fid,'name',f1,'section','Специальная',
        'kind',fkind,'unit','шт.',
        'details',jsonb_build_array(d1_id, d2_id, d1_id)
    ), 'оснастка: изменение связей с деталями');
    IF (SELECT count(*) FROM stock_fixture_detail WHERE fixture_id = fid) <> 2
       OR NOT EXISTS (SELECT FROM stock_fixture_detail
                      WHERE fixture_id = fid AND detail_id = d1_id)
       OR NOT EXISTS (SELECT FROM stock_fixture_detail
                      WHERE fixture_id = fid AND detail_id = d2_id) THEN
        RAISE EXCEPTION 'stock.sql FAIL: связи с деталями изменены неверно';
    END IF;

    -- Ошибка связи с несуществующей деталью не должна менять оснастку и связи.
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','fixture','id',fid,'name',f1,'section','Комплектующие',
        'kind',fkind,'unit','шт.','details',jsonb_build_array(-1)
    ), bad_fields, 'оснастка: несуществующая деталь');
    IF (SELECT section FROM stock_fixture WHERE id = fid) <> 'Специальная'
       OR (SELECT count(*) FROM stock_fixture_detail WHERE fixture_id = fid) <> 2 THEN
        RAISE EXCEPTION 'stock.sql FAIL: ошибка связи с деталью не откатила изменение оснастки';
    END IF;

    -- Некорректный идентификатор детали.
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','fixture','id',fid,'name',f1,'section','Специальная',
        'kind',fkind,'unit','шт.','details',jsonb_build_array('bad-detail-id')
    ), bad_fields, 'оснастка: некорректный идентификатор детали');
    IF (SELECT count(*) FROM stock_fixture_detail WHERE fixture_id = fid) <> 2 THEN
        RAISE EXCEPTION 'stock.sql FAIL: некорректный идентификатор детали изменил связи';
    END IF;

    -- Прочие ошибки оснастки.
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','fixture','id',-1,'name',prefix || '_ghost_fixture',
        'section','Универсальная','kind',fkind,'unit','шт.','details','[]'::jsonb
    ), 'Оснастка не найдена', 'оснастка: изменение несуществующей');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','fixture','name',prefix || '_bad_fixture','section','Нет',
        'kind',fkind,'unit','шт.','details','[]'::jsonb
    ), bad_fields, 'оснастка: неверный раздел');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','fixture','name',prefix || '_bad_fixture_detail','section','Универсальная',
        'kind',fkind,'unit','шт.','details',jsonb_build_array(-1)
    ), bad_fields, 'оснастка: создание со ссылкой на несуществующую деталь');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','fixture','id',fid,'name',f1,'section','Специальная',
        'kind',fkind,'unit','кг','details',jsonb_build_array(d1_id,d2_id)
    ), bad_fields, 'оснастка: неверная единица учёта');
    IF (SELECT unit FROM stock_fixture WHERE id = fid) <> 'шт.' THEN
        RAISE EXCEPTION 'stock.sql FAIL: единица оснастки изменилась после ошибки';
    END IF;

    -- Приход: первый складской документ.
    PERFORM pg_temp.stock_test_ok(jsonb_build_object(
        'action','receive','key',fkey,'qty',10,'notes','stock.sql: приход'
    ), 'приход 10 шт.');
    IF (SELECT qty_on_stock FROM stock_fixture WHERE id = fid) <> 10
       OR (SELECT qty_in_use FROM stock_fixture WHERE id = fid) <> 0 THEN
        RAISE EXCEPTION 'stock.sql FAIL: остатки после прихода неверны';
    END IF;

    -- Ошибки прихода.
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','receive','key',fkey,'qty',0
    ), bad_qty, 'приход: нулевое количество');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','receive','key','fixture:' || (-1),'qty',1
    ), not_found, 'приход: неизвестная позиция');

    -- После первой операции единицу учёта менять нельзя.
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','fixture','id',fid,'name',f1,'section','Специальная',
        'kind',fkind,'unit','компл.','details',jsonb_build_array(d1_id,d2_id)
    ), 'После первой операции менять единицу учёта нельзя',
       'оснастка: смена единицы после складской операции');
    IF (SELECT unit FROM stock_fixture WHERE id = fid) <> 'шт.'
       OR (SELECT count(*) FROM stock_fixture_detail WHERE fixture_id = fid) <> 2 THEN
        RAISE EXCEPTION 'stock.sql FAIL: запрет смены единицы повредил оснастку';
    END IF;

    -- Ошибки выдачи.
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','issue','key',fkey,'qty',0,'to_id',emp1_id
    ), bad_qty, 'выдача: нулевое количество');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','issue','key','fixture:' || (-1),'qty',1,'to_id',emp1_id
    ), not_found, 'выдача: неизвестная позиция');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','issue','key',fkey,'qty',11,'to_id',emp1_id
    ), 'Недостаточно на складе', 'выдача: недостаточно на складе');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','issue','key',fkey,'qty',1
    ), 'Выберите сотрудника или укажите станок', 'выдача: не выбран получатель');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','issue','key',fkey,'qty',1,'to_machine',prefix || '_no_machine'
    ), 'Станок не найден. Обновите справочник', 'выдача: неизвестный станок');

    PERFORM pg_temp.stock_test_ok(jsonb_build_object(
        'action','issue','key',fkey,'qty',4,'to_id',emp1_id,'notes','stock.sql: выдача сотруднику'
    ), 'выдача 4 шт. сотруднику');
    PERFORM pg_temp.stock_test_ok(jsonb_build_object(
        'action','issue','key',fkey,'qty',2,'to_machine',m1,'notes','stock.sql: выдача на станок'
    ), 'выдача 2 шт. на станок');
    IF (SELECT qty_on_stock FROM stock_fixture WHERE id = fid) <> 4
       OR (SELECT qty_in_use FROM stock_fixture WHERE id = fid) <> 6
       OR (SELECT qty FROM stock_holding
           WHERE key = fkey AND employee_id = emp1_id AND machine = '') <> 4
       OR (SELECT qty FROM stock_holding
           WHERE key = fkey AND employee_id IS NULL AND machine = m1) <> 2 THEN
        RAISE EXCEPTION 'stock.sql FAIL: остатки после выдачи неверны';
    END IF;

    -- Ошибки возврата.
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','return','key',fkey,'qty',0,'from_id',emp1_id
    ), bad_qty, 'возврат: нулевое количество');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','return','key','fixture:' || (-1),'qty',1,'from_id',emp1_id
    ), not_found, 'возврат: неизвестная позиция');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','return','key',fkey,'qty',1
    ), 'У получателя недостаточно единиц', 'возврат: не указан получатель');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','return','key',fkey,'qty',5,'from_id',emp1_id
    ), 'У получателя недостаточно единиц', 'возврат: больше, чем выдано');

    PERFORM pg_temp.stock_test_ok(jsonb_build_object(
        'action','return','key',fkey,'qty',1,'from_id',emp1_id,'notes','stock.sql: возврат'
    ), 'возврат 1 шт. от сотрудника');
    IF (SELECT qty_on_stock FROM stock_fixture WHERE id = fid) <> 5
       OR (SELECT qty_in_use FROM stock_fixture WHERE id = fid) <> 5
       OR (SELECT qty FROM stock_holding
           WHERE key = fkey AND employee_id = emp1_id AND machine = '') <> 3 THEN
        RAISE EXCEPTION 'stock.sql FAIL: остатки после возврата неверны';
    END IF;

    -- Успешное переименование станка переносит его остатки в stock_holding.
    PERFORM pg_temp.stock_test_ok(jsonb_build_object(
        'action','machine','id',machine1_id,'name',m1r
    ), 'станок: успешное переименование');
    IF (SELECT name FROM stock_machine WHERE id = machine1_id) <> m1r
       OR NOT EXISTS (SELECT FROM stock_holding
                      WHERE key = fkey AND employee_id IS NULL AND machine = m1r AND qty = 2)
       OR EXISTS (SELECT FROM stock_holding
                  WHERE key = fkey AND employee_id IS NULL AND machine = m1) THEN
        RAISE EXCEPTION 'stock.sql FAIL: переименование станка не перенесло остатки';
    END IF;

    -- Ошибки перемещения.
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','transfer','key',fkey,'qty',0,'from_id',emp1_id,'to_id',emp2_id
    ), bad_qty, 'перемещение: нулевое количество');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','transfer','key','fixture:' || (-1),'qty',1,'from_id',emp1_id,'to_id',emp2_id
    ), not_found, 'перемещение: неизвестная позиция');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','transfer','key',fkey,'qty',1,'from_id',emp1_id
    ), 'Выберите сотрудника или укажите станок', 'перемещение: не выбран получатель');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','transfer','key',fkey,'qty',1,'from_id',emp1_id,'to_id',emp1_id
    ), 'Выберите другого получателя', 'перемещение: тот же сотрудник');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','transfer','key',fkey,'qty',1,'from_machine',m1r,'to_machine',m1r
    ), 'Выберите другого получателя', 'перемещение: тот же станок');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','transfer','key',fkey,'qty',1,'from_id',emp1_id,
        'to_machine',prefix || '_no_machine'
    ), 'Станок не найден. Обновите справочник', 'перемещение: неизвестный станок');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','transfer','key',fkey,'qty',4,'from_id',emp1_id,'to_id',emp2_id
    ), 'У получателя недостаточно единиц', 'перемещение: недостаточно у источника');

    PERFORM pg_temp.stock_test_ok(jsonb_build_object(
        'action','transfer','key',fkey,'qty',2,'from_id',emp1_id,'to_id',emp2_id,
        'notes','stock.sql: перемещение сотруднику'
    ), 'перемещение 2 шт. сотруднику');
    PERFORM pg_temp.stock_test_ok(jsonb_build_object(
        'action','transfer','key',fkey,'qty',1,'from_machine',m1r,'to_id',emp2_id,
        'notes','stock.sql: перемещение со станка'
    ), 'перемещение 1 шт. со станка');
    IF (SELECT qty_on_stock FROM stock_fixture WHERE id = fid) <> 5
       OR (SELECT qty_in_use FROM stock_fixture WHERE id = fid) <> 5
       OR (SELECT qty FROM stock_holding
           WHERE key = fkey AND employee_id = emp1_id AND machine = '') <> 1
       OR (SELECT qty FROM stock_holding
           WHERE key = fkey AND employee_id = emp2_id AND machine = '') <> 3
       OR (SELECT qty FROM stock_holding
           WHERE key = fkey AND employee_id IS NULL AND machine = m1r) <> 1 THEN
        RAISE EXCEPTION 'stock.sql FAIL: остатки после перемещения неверны';
    END IF;

    -- Ошибки списания.
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','writeoff','key',fkey,'qty',0
    ), bad_qty, 'списание: нулевое количество');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','writeoff','key','fixture:' || (-1),'qty',1
    ), not_found, 'списание: неизвестная позиция');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','writeoff','key',fkey,'qty',6
    ), 'Недостаточно на складе', 'списание: больше остатка на складе');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','writeoff','key',fkey,'qty',2,
        'from_holding',true,'from_id',emp1_id
    ), 'У получателя недостаточно единиц', 'списание: больше остатка у получателя');
    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','writeoff','key',fkey,'qty',1,'from_holding',true
    ), 'У получателя недостаточно единиц', 'списание: не указан держатель');

    PERFORM pg_temp.stock_test_ok(jsonb_build_object(
        'action','writeoff','key',fkey,'qty',1,'notes','stock.sql: списание со склада'
    ), 'списание 1 шт. со склада');
    PERFORM pg_temp.stock_test_ok(jsonb_build_object(
        'action','writeoff','key',fkey,'qty',1,
        'from_holding',true,'from_id',emp2_id,'notes','stock.sql: списание у сотрудника'
    ), 'списание 1 шт. у сотрудника');

    IF (SELECT qty_on_stock FROM stock_fixture WHERE id = fid) <> 4
       OR (SELECT qty_in_use FROM stock_fixture WHERE id = fid) <> 4
       OR (SELECT coalesce(sum(qty),0) FROM stock_holding WHERE key = fkey) <> 4
       OR (SELECT qty FROM stock_holding
           WHERE key = fkey AND employee_id = emp1_id AND machine = '') <> 1
       OR (SELECT qty FROM stock_holding
           WHERE key = fkey AND employee_id = emp2_id AND machine = '') <> 2
       OR (SELECT qty FROM stock_holding
           WHERE key = fkey AND employee_id IS NULL AND machine = m1r) <> 1 THEN
        RAISE EXCEPTION 'stock.sql FAIL: итоговые остатки после списаний неверны';
    END IF;

    IF (SELECT count(DISTINCT action) FROM stock_move
        WHERE key = fkey
          AND action IN ('issue','return','receive','transfer','writeoff')) <> 5 THEN
        RAISE EXCEPTION 'stock.sql FAIL: в истории отсутствуют не все 5 операций';
    END IF;
    IF NOT EXISTS (SELECT FROM stock_move
                   WHERE key = fkey AND action = 'writeoff' AND qty = 1
                     AND from_id IS NULL AND from_name = 'Склад')
       OR NOT EXISTS (SELECT FROM stock_move
                      WHERE key = fkey AND action = 'writeoff' AND qty = 1
                        AND from_id = emp2_id AND from_name = e2) THEN
        RAISE EXCEPTION 'stock.sql FAIL: история списаний заполнена неверно';
    END IF;

    IF (SELECT count(*) FROM stock_fixture_detail WHERE fixture_id = fid) <> 2
       OR NOT EXISTS (SELECT FROM stock_fixture_detail
                      WHERE fixture_id = fid AND detail_id = d1_id)
       OR NOT EXISTS (SELECT FROM stock_fixture_detail
                      WHERE fixture_id = fid AND detail_id = d2_id) THEN
        RAISE EXCEPTION 'stock.sql FAIL: связи с деталями потеряны после операций';
    END IF;

    PERFORM pg_temp.stock_test_error(jsonb_build_object(
        'action','unknown','key',fkey
    ), 'Неизвестная операция', 'неизвестная операция');

    RAISE NOTICE 'stock.sql: все проверки пройдены';
END;
$test$;

ROLLBACK;
