\set ON_ERROR_STOP on

BEGIN;

CREATE FUNCTION pg_temp.stock_integrity_ok(p jsonb, label text) RETURNS jsonb
LANGUAGE plpgsql AS $$
DECLARE
    r jsonb;
BEGIN
    r := public.workshop_stock(p);
    IF r ? 'error' THEN
        RAISE EXCEPTION 'stock_integrity.sql FAIL [%]: неожиданная ошибка: %', label, r->>'error';
    END IF;
    RETURN r;
END;
$$;

CREATE FUNCTION pg_temp.stock_integrity_forbidden(sql text, label text) RETURNS void
LANGUAGE plpgsql AS $$
BEGIN
    BEGIN
        EXECUTE sql;
    EXCEPTION WHEN raise_exception THEN
        RETURN;
    END;
    RAISE EXCEPTION 'stock_integrity.sql FAIL [%]: операция должна быть запрещена', label;
END;
$$;

DO $test$
DECLARE
    prefix text := '__stock_integrity_' || pg_backend_pid() || '_' || txid_current();
    emp_name text := prefix || '_employee';
    fkind text := prefix || '_kind';
    emp_id bigint;
    d_active1 bigint;
    d_active2 bigint;
    d_hidden bigint;
    fid bigint;
    fkey text;
    zero_fid bigint;
    old_fid bigint;
    old_key text;
    old2_fid bigint;
    old2_key text;
    old3_fid bigint;
    old3_key text;
BEGIN
    PERFORM pg_temp.stock_integrity_ok(
        jsonb_build_object('action','employee','name',emp_name), 'создание сотрудника');
    SELECT id INTO emp_id FROM stock_employee WHERE name = emp_name;
    IF emp_id IS NULL THEN
        RAISE EXCEPTION 'stock_integrity.sql FAIL: сотрудник не создан';
    END IF;

    -- Детали для проверки сохранения скрытых связей.
    INSERT INTO details_catalog(name, part_number)
    VALUES (prefix || '_detail_1', prefix || '_D1') RETURNING id INTO d_active1;
    INSERT INTO details_catalog(name, part_number)
    VALUES (prefix || '_detail_2', prefix || '_D2') RETURNING id INTO d_active2;
    INSERT INTO details_catalog(name, part_number)
    VALUES (prefix || '_detail_hidden', prefix || '_DH') RETURNING id INTO d_hidden;

    PERFORM pg_temp.stock_integrity_ok(jsonb_build_object(
        'action','fixture','name',prefix || '_fixture','section','Универсальная',
        'kind',fkind,'unit','шт.','details',jsonb_build_array(d_active1)
    ), 'создание оснастки');
    SELECT id INTO fid FROM stock_fixture WHERE name = prefix || '_fixture';
    IF fid IS NULL THEN
        RAISE EXCEPTION 'stock_integrity.sql FAIL: оснастка не создана';
    END IF;
    fkey := 'fixture:' || fid;
    INSERT INTO stock_fixture_detail(fixture_id, detail_id) VALUES (fid, d_hidden);
    UPDATE details_catalog SET is_deleted = true WHERE id = d_hidden;
    PERFORM pg_temp.stock_integrity_forbidden(
        format('INSERT INTO stock_fixture_detail VALUES (%s,%s)', fid, d_hidden),
        'новая привязка скрытой детали');

    -- Редактирование карточки: активную связь можно убрать/добавить,
    -- связь со скрытой деталью остаётся.
    PERFORM pg_temp.stock_integrity_ok(jsonb_build_object(
        'action','fixture','id',fid,'name',prefix || '_fixture',
        'section','Специальная','kind',fkind,'unit','шт.',
        'details',jsonb_build_array(d_active2)
    ), 'редактирование оснастки с сохранением скрытой связи');
    IF (SELECT count(*) FROM stock_fixture_detail WHERE fixture_id = fid) <> 2
       OR NOT EXISTS (SELECT FROM stock_fixture_detail
                      WHERE fixture_id = fid AND detail_id = d_hidden)
       OR NOT EXISTS (SELECT FROM stock_fixture_detail
                      WHERE fixture_id = fid AND detail_id = d_active2)
       OR EXISTS (SELECT FROM stock_fixture_detail
                  WHERE fixture_id = fid AND detail_id = d_active1) THEN
        RAISE EXCEPTION 'stock_integrity.sql FAIL: скрытая связь потеряна или активные связи изменены неверно';
    END IF;

    -- Повторная передача скрытой детали в карточке не создаёт дубль.
    PERFORM pg_temp.stock_integrity_ok(jsonb_build_object(
        'action','fixture','id',fid,'name',prefix || '_fixture',
        'section','Специальная','kind',fkind,'unit','шт.',
        'details',jsonb_build_array(d_hidden, d_active2, d_active2)
    ), 'редактирование оснастки без дублей деталей');
    IF (SELECT count(*) FROM stock_fixture_detail WHERE fixture_id = fid) <> 2
       OR (SELECT count(*) FROM stock_fixture_detail
           WHERE fixture_id = fid AND detail_id = d_hidden) <> 1
       OR (SELECT count(*) FROM stock_fixture_detail
           WHERE fixture_id = fid AND detail_id = d_active2) <> 1 THEN
        RAISE EXCEPTION 'stock_integrity.sql FAIL: после редактирования карточки появились дубли связей';
    END IF;

    -- Остаток на складе: скрывать и физически удалять позицию нельзя.
    PERFORM pg_temp.stock_integrity_ok(jsonb_build_object(
        'action','receive','key',fkey,'qty',2
    ), 'приход 2 шт.');
    PERFORM pg_temp.stock_integrity_forbidden(
        format('UPDATE stock_fixture SET is_deleted=true WHERE id=%s', fid),
        'скрытие позиции с остатком на складе');
    PERFORM pg_temp.stock_integrity_forbidden(
        format('DELETE FROM stock_fixture WHERE id=%s', fid),
        'физическое удаление позиции с остатком на складе');
    IF NOT EXISTS (SELECT FROM stock_fixture
                   WHERE id = fid AND NOT is_deleted
                     AND qty_on_stock = 2 AND qty_in_use = 0) THEN
        RAISE EXCEPTION 'stock_integrity.sql FAIL: запрет повредил позицию с остатком на складе';
    END IF;

    -- Выданное количество тоже является остатком.
    PERFORM pg_temp.stock_integrity_ok(jsonb_build_object(
        'action','issue','key',fkey,'qty',2,'to_id',emp_id
    ), 'выдача 2 шт.');
    PERFORM pg_temp.stock_integrity_forbidden(
        format('UPDATE stock_fixture SET is_deleted=true WHERE id=%s', fid),
        'скрытие позиции с выданным остатком');
    PERFORM pg_temp.stock_integrity_forbidden(
        format('DELETE FROM stock_fixture WHERE id=%s', fid),
        'физическое удаление позиции с выданным остатком');
    IF NOT EXISTS (SELECT FROM stock_fixture
                   WHERE id = fid AND NOT is_deleted
                     AND qty_on_stock = 0 AND qty_in_use = 2) THEN
        RAISE EXCEPTION 'stock_integrity.sql FAIL: запрет повредил позицию с выданным остатком';
    END IF;

    -- Позицию без остатка скрывать и удалять можно.
    PERFORM pg_temp.stock_integrity_ok(jsonb_build_object(
        'action','fixture','name',prefix || '_zero','section','Универсальная',
        'kind',fkind,'unit','шт.','details','[]'::jsonb
    ), 'создание оснастки без остатка');
    SELECT id INTO zero_fid FROM stock_fixture WHERE name = prefix || '_zero';
    EXECUTE format('UPDATE stock_fixture SET is_deleted=true WHERE id=%s', zero_fid);
    IF NOT EXISTS (SELECT FROM stock_fixture WHERE id = zero_fid AND is_deleted) THEN
        RAISE EXCEPTION 'stock_integrity.sql FAIL: позицию без остатка не удалось скрыть';
    END IF;
    EXECUTE format('DELETE FROM stock_fixture WHERE id=%s', zero_fid);
    IF EXISTS (SELECT FROM stock_fixture WHERE id = zero_fid) THEN
        RAISE EXCEPTION 'stock_integrity.sql FAIL: позицию без остатка не удалось удалить';
    END IF;

    -- Восстановление старой скрытой позиции: только разница до qty_in_use
    -- добавляется в «Не распределено».
    INSERT INTO stock_fixture(name,section,kind,unit,attrs,qty_in_use,is_deleted)
    VALUES (prefix || '_old_hidden','Универсальная',fkind,'шт.','{}'::jsonb,5,true)
    RETURNING id INTO old_fid;
    old_key := 'fixture:' || old_fid;
    DELETE FROM stock_holding WHERE key = old_key;
    INSERT INTO stock_holding(key,employee_id,machine,qty)
    VALUES (old_key,emp_id,'',2);
    UPDATE stock_fixture SET is_deleted = false WHERE id = old_fid;
    IF NOT EXISTS (SELECT FROM stock_fixture WHERE id = old_fid AND NOT is_deleted) THEN
        RAISE EXCEPTION 'stock_integrity.sql FAIL: скрытая позиция не восстановлена';
    END IF;
    IF (SELECT coalesce(sum(qty),0) FROM stock_holding WHERE key = old_key) <> 5
       OR (SELECT qty FROM stock_holding
           WHERE key = old_key AND employee_id = emp_id AND machine = '') <> 2
       OR (SELECT count(*) FROM stock_holding
           WHERE key = old_key AND employee_id IS NULL AND machine = '') <> 1
       OR (SELECT qty FROM stock_holding
           WHERE key = old_key AND employee_id IS NULL AND machine = '') <> 3 THEN
        RAISE EXCEPTION 'stock_integrity.sql FAIL: восстановление добавило неверную разницу в Не распределено';
    END IF;

    -- Если строка «Не распределено» уже есть, разница прибавляется к ней без дубля.
    INSERT INTO stock_fixture(name,section,kind,unit,attrs,qty_in_use,is_deleted)
    VALUES (prefix || '_old_hidden_2','Универсальная',fkind,'шт.','{}'::jsonb,4,true)
    RETURNING id INTO old2_fid;
    old2_key := 'fixture:' || old2_fid;
    DELETE FROM stock_holding WHERE key = old2_key;
    INSERT INTO stock_holding(key,employee_id,machine,qty)
    VALUES (old2_key,NULL,'',1);
    UPDATE stock_fixture SET is_deleted = false WHERE id = old2_fid;
    IF (SELECT count(*) FROM stock_holding
        WHERE key = old2_key AND employee_id IS NULL AND machine = '') <> 1
       OR (SELECT qty FROM stock_holding
           WHERE key = old2_key AND employee_id IS NULL AND machine = '') <> 4
       OR (SELECT coalesce(sum(qty),0) FROM stock_holding WHERE key = old2_key) <> 4 THEN
        RAISE EXCEPTION 'stock_integrity.sql FAIL: строка Не распределено задублировалась или заполнена неверно';
    END IF;

    -- Восстановление не должно скрывать превышение суммы выдач.
    INSERT INTO stock_fixture(name,section,kind,unit,attrs,qty_in_use,is_deleted)
    VALUES (prefix || '_old_hidden_3','Универсальная',fkind,'шт.','{}'::jsonb,1,true)
    RETURNING id INTO old3_fid;
    old3_key := 'fixture:' || old3_fid;
    DELETE FROM stock_holding WHERE key = old3_key;
    INSERT INTO stock_holding(key,employee_id,machine,qty)
    VALUES (old3_key,emp_id,'',2);
    PERFORM pg_temp.stock_integrity_forbidden(
        format('UPDATE stock_fixture SET is_deleted=false WHERE id=%s', old3_fid),
        'выдачи превышают количество в работе');
    UPDATE stock_holding SET qty=1 WHERE key = old3_key;
    UPDATE stock_fixture SET is_deleted = false WHERE id = old3_fid;
    IF EXISTS (SELECT FROM stock_holding
               WHERE key = old3_key AND employee_id IS NULL AND machine = '')
       OR (SELECT coalesce(sum(qty),0) FROM stock_holding WHERE key = old3_key) <> 1 THEN
        RAISE EXCEPTION 'stock_integrity.sql FAIL: лишняя разница добавлена в Не распределено';
    END IF;

    RAISE NOTICE 'stock_integrity.sql: все проверки пройдены';
END;
$test$;

ROLLBACK;
