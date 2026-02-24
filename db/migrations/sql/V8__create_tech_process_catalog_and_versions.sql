-- V8: карточка техпроцесса и версии техпроцесса.
-- Взаимодействие:
-- - Требует public.details_catalog из V5 (пара detail_id + detail_global_id FK).
-- - Использует public.global_object_registry из V3 (global_id + sync-триггер).
-- - Кэширует количество версий в tech_process_catalog.version_quantity.
-- - Файлы версий выносятся в следующую миграцию V9.
CREATE TABLE IF NOT EXISTS public.tech_process_catalog (
    -- id: первичный ключ техпроцесса
    id BIGSERIAL PRIMARY KEY,
    -- global_id: глобальный идентификатор записи из реестра
    global_id BIGINT NOT NULL,

    -- detail_id: ссылка на деталь
    detail_id BIGINT NOT NULL,
    -- detail_global_id: глобальный идентификатор детали из details_catalog
    detail_global_id BIGINT NOT NULL,

    -- карточка техпроцесса
    process_code TEXT NOT NULL,
    name TEXT NOT NULL,
    process_kind TEXT NOT NULL DEFAULT 'main',
    status TEXT NOT NULL DEFAULT 'черновик',
    notes TEXT NULL,

    -- кэш-количество версий техпроцесса (все записи из tech_process_versions для tech_process_id)
    version_quantity BIGINT NOT NULL DEFAULT 0,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT tech_process_catalog_global_id_uniq UNIQUE (global_id),
    CONSTRAINT tech_process_catalog_detail_pair_fk
      FOREIGN KEY (detail_id, detail_global_id)
      REFERENCES public.details_catalog(id, global_id)
      ON DELETE CASCADE
      ON UPDATE CASCADE,
    CONSTRAINT tech_process_catalog_detail_code_uniq UNIQUE (detail_id, process_code),
    CONSTRAINT tech_process_catalog_global_id_fk
      FOREIGN KEY (global_id)
      REFERENCES public.global_object_registry(global_id)
);

CREATE INDEX IF NOT EXISTS idx_tech_process_catalog_detail_id
    ON public.tech_process_catalog (detail_id);

CREATE INDEX IF NOT EXISTS idx_tech_process_catalog_detail_pair
    ON public.tech_process_catalog (detail_id, detail_global_id);

CREATE INDEX IF NOT EXISTS idx_tech_process_catalog_status
    ON public.tech_process_catalog (status);

CREATE INDEX IF NOT EXISTS idx_tech_process_catalog_soft_delete
    ON public.tech_process_catalog (is_deleted, deleted_at);

-- Trigger function: sync_tech_process_catalog_to_registry
-- Что делает:
-- - BEFORE INSERT: гарантирует наличие записи в global_object_registry для
--   object_type='tech_process' и записывает полученный global_id в NEW.global_id.
-- - BEFORE DELETE: удаляет запись из global_object_registry для удаляемого техпроцесса.
-- Зачем нужен:
-- - Поддерживает согласованность между карточкой техпроцесса и глобальным реестром объектов.
CREATE OR REPLACE FUNCTION public.sync_tech_process_catalog_to_registry()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.id IS NULL) THEN
      NEW.id := nextval('public.tech_process_catalog_id_seq');
    END IF;

    IF (NEW.global_id IS NULL) THEN
      INSERT INTO public.global_object_registry (object_type, object_id)
      VALUES ('tech_process', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    ELSE
      INSERT INTO public.global_object_registry (global_id, object_type, object_id)
      VALUES (NEW.global_id, 'tech_process', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    DELETE FROM public.global_object_registry
     WHERE object_type = 'tech_process'
       AND object_id = OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_tech_process_catalog_to_registry ON public.tech_process_catalog;

-- Trigger: trg_sync_tech_process_catalog_to_registry
-- Точка срабатывания: BEFORE INSERT OR DELETE ON public.tech_process_catalog
-- Назначение:
-- - На INSERT синхронизирует/создает global_id в global_object_registry.
-- - На DELETE удаляет соответствующую запись из global_object_registry.
CREATE TRIGGER trg_sync_tech_process_catalog_to_registry
BEFORE INSERT OR DELETE ON public.tech_process_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_tech_process_catalog_to_registry();

-- Trigger function: sync_tech_process_catalog_detail_global_id
-- Что делает:
-- - BEFORE INSERT/UPDATE синхронизирует пару detail_id + detail_global_id с details_catalog.
-- - Если передано только одно поле (detail_id или detail_global_id), второе подставляется автоматически.
-- - Если переданы оба и они не соответствуют одной записи details_catalog, выбрасывает ошибку.
CREATE OR REPLACE FUNCTION public.sync_tech_process_catalog_detail_global_id()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
DECLARE
  v_detail_id BIGINT;
  v_detail_global_id BIGINT;
BEGIN
  IF NEW.detail_id IS NULL AND NEW.detail_global_id IS NULL THEN
    RAISE EXCEPTION 'both detail_id and detail_global_id are NULL';
  END IF;

  IF NEW.detail_id IS NOT NULL THEN
    SELECT d.id, d.global_id
      INTO v_detail_id, v_detail_global_id
      FROM public.details_catalog d
     WHERE d.id = NEW.detail_id;
  ELSE
    SELECT d.id, d.global_id
      INTO v_detail_id, v_detail_global_id
      FROM public.details_catalog d
     WHERE d.global_id = NEW.detail_global_id;
  END IF;

  IF v_detail_id IS NULL THEN
    IF NEW.detail_id IS NOT NULL THEN
      RAISE EXCEPTION 'detail_id % not found in details_catalog', NEW.detail_id;
    END IF;

    RAISE EXCEPTION 'detail_global_id % not found in details_catalog', NEW.detail_global_id;
  END IF;

  IF NEW.detail_id IS NULL THEN
    NEW.detail_id := v_detail_id;
  ELSIF NEW.detail_id <> v_detail_id THEN
    RAISE EXCEPTION
      'detail_id % does not match details_catalog.id % for detail_global_id %',
      NEW.detail_id, v_detail_id, NEW.detail_global_id;
  END IF;

  IF NEW.detail_global_id IS NULL THEN
    NEW.detail_global_id := v_detail_global_id;
  ELSIF NEW.detail_global_id <> v_detail_global_id THEN
    RAISE EXCEPTION
      'detail_global_id % does not match details_catalog.global_id % for detail_id %',
      NEW.detail_global_id, v_detail_global_id, NEW.detail_id;
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_tech_process_catalog_detail_global_id ON public.tech_process_catalog;

CREATE TRIGGER trg_sync_tech_process_catalog_detail_global_id
BEFORE INSERT OR UPDATE OF detail_id, detail_global_id ON public.tech_process_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_tech_process_catalog_detail_global_id();

-- Trigger function: sync_tech_process_count
-- Что делает:
-- - AFTER INSERT:
--   пересчитывает и записывает актуальное количество НЕ удаленных (is_deleted=false)
--   техпроцессов для NEW.detail_id в details_catalog.tech_process_count.
-- - AFTER UPDATE:
--   если техпроцесс перенесли на другую деталь (detail_id изменился), пересчитывает
--   счетчик и для OLD.detail_id, и для NEW.detail_id.
--   В остальных случаях пересчитывает счетчик для NEW.detail_id
--   (включая смену is_deleted/status).
-- - AFTER DELETE:
--   пересчитывает счетчик для OLD.detail_id.
-- Зачем нужен:
-- - Поддерживает кэш-поле tech_process_count без ручной логики на уровне приложения.
CREATE OR REPLACE FUNCTION public.sync_tech_process_count()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    UPDATE public.details_catalog d
       SET tech_process_count = (
         SELECT COUNT(*)::BIGINT
           FROM public.tech_process_catalog x
          WHERE x.detail_id = NEW.detail_id
            AND x.is_deleted = false
       )
     WHERE d.id = NEW.detail_id;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    IF (NEW.detail_id <> OLD.detail_id) THEN
      UPDATE public.details_catalog d
         SET tech_process_count = (
           SELECT COUNT(*)::BIGINT
             FROM public.tech_process_catalog x
            WHERE x.detail_id = OLD.detail_id
              AND x.is_deleted = false
         )
       WHERE d.id = OLD.detail_id;
    END IF;

    UPDATE public.details_catalog d
       SET tech_process_count = (
         SELECT COUNT(*)::BIGINT
           FROM public.tech_process_catalog x
          WHERE x.detail_id = NEW.detail_id
            AND x.is_deleted = false
       )
     WHERE d.id = NEW.detail_id;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    UPDATE public.details_catalog d
       SET tech_process_count = (
         SELECT COUNT(*)::BIGINT
           FROM public.tech_process_catalog x
          WHERE x.detail_id = OLD.detail_id
            AND x.is_deleted = false
       )
     WHERE d.id = OLD.detail_id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_tech_process_count ON public.tech_process_catalog;

-- Trigger: trg_sync_tech_process_count
-- Точка срабатывания: AFTER INSERT OR UPDATE OR DELETE ON public.tech_process_catalog
-- Назначение:
-- - После любого изменения в tech_process_catalog синхронизирует кэш-счетчик
--   details_catalog.tech_process_count (все не удаленные техпроцессы).
CREATE TRIGGER trg_sync_tech_process_count
AFTER INSERT OR UPDATE OR DELETE ON public.tech_process_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_tech_process_count();

CREATE TABLE IF NOT EXISTS public.tech_process_versions (
    -- id: первичный ключ версии
    id BIGSERIAL PRIMARY KEY,

    -- tech_process_id: ссылка на карточку техпроцесса
    tech_process_id BIGINT NOT NULL REFERENCES public.tech_process_catalog(id) ON DELETE CASCADE,

    -- версия/ревизия и статус
    version_num INTEGER NOT NULL,
    revision TEXT NOT NULL,
    status TEXT NOT NULL DEFAULT 'черновик',

    -- пояснения по изменению
    change_reason TEXT NULL,
    change_summary TEXT NULL,

    -- период действия
    effective_from TIMESTAMPTZ NULL,
    effective_to TIMESTAMPTZ NULL,

    -- служебные поля
    approved_by TEXT NULL,
    approved_at TIMESTAMPTZ NULL,
    notes TEXT NULL,
    -- кэш-количество файлов версии (все записи из tech_process_files для version_id)
    file_version_quantity BIGINT NOT NULL DEFAULT 0,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT tech_process_versions_process_version_uniq UNIQUE (tech_process_id, version_num),
    CONSTRAINT tech_process_versions_version_positive_chk CHECK (version_num > 0),
    CONSTRAINT tech_process_versions_dates_chk
      CHECK (effective_to IS NULL OR effective_from IS NULL OR effective_to > effective_from)
);

CREATE INDEX IF NOT EXISTS idx_tech_process_versions_process_id
    ON public.tech_process_versions (tech_process_id);

CREATE INDEX IF NOT EXISTS idx_tech_process_versions_process_status
    ON public.tech_process_versions (tech_process_id, status);

CREATE INDEX IF NOT EXISTS idx_tech_process_versions_soft_delete
    ON public.tech_process_versions (is_deleted, deleted_at);

-- Trigger function: sync_version_quantity
-- Что делает:
-- - AFTER INSERT: пересчитывает количество версий для NEW.tech_process_id.
-- - AFTER UPDATE: если tech_process_id изменился, пересчитывает для OLD.tech_process_id и NEW.tech_process_id.
-- - AFTER DELETE: пересчитывает количество версий для OLD.tech_process_id.
-- Важно:
-- - Считает все записи (включая is_deleted = true), по требованиям бизнес-логики.
CREATE OR REPLACE FUNCTION public.sync_version_quantity()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    UPDATE public.tech_process_catalog c
       SET version_quantity = (
         SELECT COUNT(*)::BIGINT
           FROM public.tech_process_versions v
          WHERE v.tech_process_id = NEW.tech_process_id
       )
     WHERE c.id = NEW.tech_process_id;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    IF (NEW.tech_process_id <> OLD.tech_process_id) THEN
      UPDATE public.tech_process_catalog c
         SET version_quantity = (
           SELECT COUNT(*)::BIGINT
             FROM public.tech_process_versions v
            WHERE v.tech_process_id = OLD.tech_process_id
         )
       WHERE c.id = OLD.tech_process_id;

      UPDATE public.tech_process_catalog c
         SET version_quantity = (
           SELECT COUNT(*)::BIGINT
             FROM public.tech_process_versions v
            WHERE v.tech_process_id = NEW.tech_process_id
         )
       WHERE c.id = NEW.tech_process_id;
    END IF;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    UPDATE public.tech_process_catalog c
       SET version_quantity = (
         SELECT COUNT(*)::BIGINT
           FROM public.tech_process_versions v
          WHERE v.tech_process_id = OLD.tech_process_id
       )
     WHERE c.id = OLD.tech_process_id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_version_quantity ON public.tech_process_versions;

CREATE TRIGGER trg_sync_version_quantity
AFTER INSERT OR UPDATE OR DELETE ON public.tech_process_versions
FOR EACH ROW
EXECUTE FUNCTION public.sync_version_quantity();

-- первичная синхронизация кэша на случай предзаполненных данных
UPDATE public.tech_process_catalog c
   SET version_quantity = (
     SELECT COUNT(*)::BIGINT
       FROM public.tech_process_versions v
      WHERE v.tech_process_id = c.id
   );
